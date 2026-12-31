#include "aero_audio_library.h"
#include "aero_race.h"
#include "aero_race_options.h"
#include "aero_sequence_layout.h"
#include "aero_sound_numbers.h"

enum {
    FRAME = 0x18,

    VOICE_VOLUME = 0,
    VOICE_PAN = EFFECT_PAN - EFFECT_VOLUME,
    VOICE_PITCH = EFFECT_PITCH - EFFECT_VOLUME,
    FULL_VOLUME = 0x7FFF,
    WARNING_VOLUME = 0x3FFF,

    MUSIC_SLOT = 0,

    FRAMES_PER_SECOND = 30,
    COOLDOWN_FRAMES = 8,

    PAUSE_CONTINUE = 0,
    PAUSE_RESTART = 1,
    PAUSE_QUIT = 2,
    PAUSE_CHOICES = 3,
};

void aero_stop_race_audio(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_stop_music_slot), MUSIC_SLOT, 0, 0, 0);
    for (int32_t slot = 0; slot < EFFECT_SLOT_COUNT; ++slot) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_stop_effect), slot, 0, 0, 0);
    }
    ctx->r29 = caller_stack;
}

static void play_warning(uint8_t* rdram, recomp_context* ctx, int32_t sound, int16_t volume, int8_t pan) {
    MEM_H(VOICE_VOLUME, ANNOUNCER_VOICE) = volume;
    MEM_B(VOICE_PAN, ANNOUNCER_VOICE) = pan;
    aero_play_sound(rdram, ctx, sound);
}

static int8_t warning_pan(uint8_t* rdram, uint32_t warnings) {
    if (aero_race_mode(rdram) != RACE_MODE_VERSUS) return PAN_CENTER;
    if (warnings == RACE_FLAG_WRONG_WAY_1) return PAN_LEFT;
    return warnings == RACE_FLAG_WRONG_WAY_2 ? PAN_RIGHT : PAN_CENTER;
}

void aero_update_race_warnings(uint8_t* rdram, recomp_context* ctx) {
    enum { WRONG_WAY_FRAMES = 21 };
    const uint32_t flags = MEM_HU(RACE_FLAGS, RACE_STATE);
    const uint32_t warnings = flags & (RACE_FLAG_WRONG_WAY_1 | RACE_FLAG_WRONG_WAY_2);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if ((flags & RACE_FLAG_TIME_WARNING) != 0) {
        if (GLOBAL_W(WARNING_TIMER) % FRAMES_PER_SECOND == 0) {
            aero_guest_store_f32(rdram, ANNOUNCER_VOICE, VOICE_PITCH, 1.0f);
            play_warning(rdram, ctx, SOUND_EMERGENCY_CALL, FULL_VOLUME, PAN_CENTER);
        }
        GLOBAL_W(WARNING_TIMER) = (int32_t)((uint32_t)GLOBAL_W(WARNING_TIMER) + 1);
    } else {
        GLOBAL_W(WARNING_TIMER) = 0;
        if (warnings != 0 && (uint32_t)MEM_W(RACE_CLOCK, RACE_STATE) % WRONG_WAY_FRAMES == 0) {
            play_warning(rdram, ctx, SOUND_WRONG_WAY, WARNING_VOLUME, warning_pan(rdram, warnings));
        }
    }
    ctx->r29 = caller_stack;
}

static void start_music(uint8_t* rdram, recomp_context* ctx, int32_t song) {
    GLOBAL_H(MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_play_music_slot), song, MUSIC_SLOT, 0, 0);
}

static void replace_music(uint8_t* rdram, recomp_context* ctx, int32_t song) {
    aero_stop_race_audio(rdram, ctx);
    start_music(rdram, ctx, song);
}

static void start_track_music(uint8_t* rdram, recomp_context* ctx) {
    enum { DEMO_COURSE_COUNT = 4 };
    static const uint8_t songs[DEMO_COURSE_COUNT] = {
        SONG_RUSHING_WIND, SONG_LEASHED_AEROFORCE, SONG_CITY_2065, SONG_PRIDE_AT_SPEED,
    };
    if (aero_guest_result(rdram, ctx, AERO_ENTRY(aero_is_sequence_step), SEQUENCE_NO_CONTROLLER_DEMO, 0, 0,
                          0) == 0) return;
    const int32_t track = MEM_B(SETUP_COURSE, RACE_SETUP);
    if (track >= 0 && track < DEMO_COURSE_COUNT) start_music(rdram, ctx, songs[track]);
    else GLOBAL_H(MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
}

void aero_setup_race_audio(uint8_t* rdram, recomp_context* ctx) {
    const int32_t mode = MEM_BU(SETUP_MODE, RACE_SETUP);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (mode <= RACE_MODE_REPLAY) aero_stop_race_audio(rdram, ctx);
    else if (mode == RACE_MODE_ATTRACT_DEMO) start_track_music(rdram, ctx);
    else if (mode == RACE_MODE_NORMAL_ENDING) replace_music(rdram, ctx, SONG_LIBERATED_MIND);
    else if (mode == RACE_MODE_PERFECT_ENDING) replace_music(rdram, ctx, SONG_MAGIC_MAKER);
    ctx->r29 = caller_stack;
}

static void replace_music_in_frame(uint8_t* rdram, recomp_context* ctx, int32_t song) {
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    replace_music(rdram, ctx, song);
    ctx->r29 = caller_stack;
}

void aero_play_song_18(uint8_t* rdram, recomp_context* ctx) { replace_music_in_frame(rdram, ctx, SONG_JOIN_HANDS); }
void aero_play_song_16(uint8_t* rdram, recomp_context* ctx) { replace_music_in_frame(rdram, ctx, SONG_LUST_TO_WIN); }

static void request_phase(uint8_t* rdram, recomp_context* ctx, int32_t phase) {
    aero_stop_race_audio(rdram, ctx);
    GLOBAL_W(SCENE_TRANSITION) = phase;
}

static void leave_race(uint8_t* rdram, recomp_context* ctx, int32_t scene) {
    request_phase(rdram, ctx, PHASE_SETUP);
    GLOBAL_W(SCENE_REQUESTED) = scene;
}

static void announce_step(uint8_t* rdram, recomp_context* ctx, int32_t step) {
    static const uint8_t usa_sounds[] = {0, SOUND_READY, SOUND_SET, SOUND_GO};
    static const uint8_t japan_sounds[] = {0, SOUND_READY_JAPAN, SOUND_SET_JAPAN, SOUND_GO};
    MEM_W(RACE_COUNTDOWN, RACE_STATE) = step;
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_SILENT) != 0) return;
    MEM_H(VOICE_VOLUME, ANNOUNCER_VOICE) = FULL_VOLUME;
    aero_play_sound(rdram, ctx, AERO_IS_JP ? japan_sounds[step] : usa_sounds[step]);
}

static void skip_intro(uint8_t* rdram, int32_t delay) {
    enum { FIRST_SKIP_FRAME = 11 };
    const uint32_t clock = MEM_W(RACE_CLOCK, RACE_STATE);
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_SKIPPED) != 0 || clock < FIRST_SKIP_FRAME) return;
    if ((GLOBAL_HU(PRESSED_BUTTONS) & BUTTON_START) == 0 || clock >= (uint32_t)delay) return;
    MEM_W(RACE_CLOCK, RACE_STATE) = delay;
    aero_set_race_flags(rdram, RACE_FLAG_SKIPPED);
}

static int32_t update_countdown(uint8_t* rdram, recomp_context* ctx) {
    enum { READY_FRAME = 105, SET_FRAME = 150, GO_FRAME = 195 };
    const int32_t delay = MEM_H(RACE_START_DELAY, RACE_STATE);
    const int32_t elapsed = (int32_t)((uint32_t)MEM_W(RACE_CLOCK, RACE_STATE) - (uint32_t)delay);
    if (elapsed < READY_FRAME) {
        MEM_W(RACE_COUNTDOWN, RACE_STATE) = COUNTDOWN_IDLE;
        skip_intro(rdram, delay);
    } else if (elapsed == READY_FRAME) {
        announce_step(rdram, ctx, COUNTDOWN_READY);
    } else if (elapsed == SET_FRAME) {
        aero_set_race_flags(rdram, RACE_FLAG_PAUSABLE);
        announce_step(rdram, ctx, COUNTDOWN_SET);
    } else if (elapsed == GO_FRAME) {
        announce_step(rdram, ctx, COUNTDOWN_GO);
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
    if (aero_race_mode(rdram) == RACE_MODE_VERSUS) apply_versus_outcome(rdram, ctx);
    else if (outcome == OUTCOME_FINISHED) request_phase(rdram, ctx, PHASE_FINISHED);
    else if (outcome != OUTCOME_NONE && (outcome != OUTCOME_WRECKED || wreck_shown(rdram, 0))) {
        request_phase(rdram, ctx, PHASE_EXIT);
    }
    ctx->r29 = caller_stack;
}

static int32_t fade_music(uint8_t* rdram, recomp_context* ctx, float rate, int32_t volume) {
    ctx->f12.fl = rate;
    return (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_fade_sequence), MUSIC_SLOT, 0, 0, volume);
}

static void leave_finished_race(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_B(RENDER_FADE_OUT, RENDER_STATE) > 0) return;
    MEM_B(RENDER_FADE_OUT, RENDER_STATE) = 0;
    GLOBAL_W(SCENE_TRANSITION) = PHASE_SETUP;
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_DEMO) == 0) {
        GLOBAL_W(SCENE_REQUESTED) = SCENE_AFTER_RACE;
    } else if (aero_race_mode(rdram) == RACE_MODE_REPLAY) {
        aero_stop_race_audio(rdram, ctx);
        GLOBAL_W(SCENE_REQUESTED) = SCENE_TRIAL_MENU;
    } else {
        GLOBAL_W(SCENE_REQUESTED) = SCENE_SEQUENCE;
    }
    if (aero_race_mode(rdram) != RACE_MODE_REPLAY) aero_publish_race_result(rdram, ctx);
}

static int finish_skip_pressed(uint8_t* rdram) {
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_SKIPPED) != 0) return 0;
    return (GLOBAL_HU(PRESSED_BUTTONS) & BUTTON_START) != 0 ||
           ((ELEMENT_HU(PRESSED_BUTTONS, 1) & BUTTON_START) != 0 && aero_race_mode(rdram) == RACE_MODE_VERSUS);
}

static void update_finished_race(uint8_t* rdram, recomp_context* ctx) {
    const int32_t wait = GLOBAL_W(FINISH_WAIT);
    if (wait == 0) {
        leave_finished_race(rdram, ctx);
        return;
    }
    int32_t remaining = (int32_t)((uint32_t)wait - 1);
    GLOBAL_W(FINISH_WAIT) = remaining;
    if (remaining == FADE_FRAMES || (remaining > FADE_FRAMES && finish_skip_pressed(rdram))) {
        remaining = FADE_FRAMES;
        GLOBAL_W(FINISH_WAIT) = remaining;
        MEM_B(RENDER_FADE_OUT, RENDER_STATE) = FADE_FRAMES;
    }
    if (remaining <= FADE_FRAMES) fade_music(rdram, ctx, 0.8f, GLOBAL_HU(MUSIC_VOLUME_OPTION));
}

static void update_leaving_race(uint8_t* rdram, recomp_context* ctx) {
    int left;
    if (MEM_H(SETUP_DEMO_SECONDS, RACE_SETUP) != 0) {
        fade_music(rdram, ctx, GLOBAL_F32(LEAVE_FADE_RATE), MUSIC_FULL_VOLUME);
        left = MEM_B(RENDER_FADE_OUT, RENDER_STATE) <= 0;
    } else if (aero_race_mode(rdram) == RACE_MODE_ATTRACT_DEMO &&
               aero_guest_result(rdram, ctx, AERO_ENTRY(aero_is_sequence_step), SEQUENCE_NO_CONTROLLER_DEMO, 0, 0,
                                 0) != 0) {
        fade_music(rdram, ctx, 0.8f, MUSIC_FULL_VOLUME);
        left = MEM_B(RENDER_FADE_OUT, RENDER_STATE) <= 0;
    } else {
        left = fade_music(rdram, ctx, 0.1f, MUSIC_FULL_VOLUME) != 0;
    }
    if (left) leave_race(rdram, ctx, SCENE_SEQUENCE);
}

static void check_demo_limit(uint8_t* rdram, recomp_context* ctx) {
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_DEMO) == 0) return;
    const uint32_t limit = (uint32_t)(MEM_H(SETUP_DEMO_SECONDS, RACE_SETUP) * FRAMES_PER_SECOND);
    if (limit >= (uint32_t)MEM_W(RACE_CLOCK, RACE_STATE)) return;
    if (aero_race_mode(rdram) == RACE_MODE_REPLAY) leave_race(rdram, ctx, SCENE_TRIAL_MENU);
    else GLOBAL_W(SCENE_TRANSITION) = PHASE_LEAVE;
}

static void update_racing(uint8_t* rdram, recomp_context* ctx) {
    enum { GO_MESSAGE_FRAMES = 205 };
    const int32_t go_message_end = MEM_H(RACE_START_DELAY, RACE_STATE) + GO_MESSAGE_FRAMES;
    if (MEM_W(RACE_COUNTDOWN, RACE_STATE) == COUNTDOWN_GO && MEM_W(RACE_CLOCK, RACE_STATE) == go_message_end) {
        MEM_W(RACE_COUNTDOWN, RACE_STATE) = COUNTDOWN_IDLE;
    }
    aero_update_race_time(rdram, ctx);
    aero_update_race_warnings(rdram, ctx);
    aero_apply_race_outcome(rdram, ctx);
}

void aero_update_race_progress(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    check_demo_limit(rdram, ctx);
    switch (GLOBAL_W(SCENE_PHASE)) {
        case PHASE_COUNTDOWN:
            if (update_countdown(rdram, ctx)) {
                GLOBAL_W(SCENE_TRANSITION) = PHASE_RACING;
                GLOBAL_W(SAVED_PHASE) = PHASE_PAUSED;
            }
            break;
        case PHASE_RACING: update_racing(rdram, ctx); break;
        case PHASE_FINISHED: update_finished_race(rdram, ctx); break;
        case PHASE_LEAVE: update_leaving_race(rdram, ctx); break;
        default: break;
    }
    MEM_W(RACE_CLOCK, RACE_STATE) = (int32_t)((uint32_t)MEM_W(RACE_CLOCK, RACE_STATE) + 1);
    const int32_t phase = GLOBAL_W(SCENE_PHASE);
    if (phase == PHASE_RACING || phase == PHASE_COUNTDOWN) {
        AERO_CALL(aero_update_standings);
    }
    ctx->r29 = caller_stack;
}

static void resume_race(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_W(PAUSE_COOLDOWN) != 0) return;
    AERO_CALL(aero_toggle_pause);
    GLOBAL_W(PAUSE_COOLDOWN) = COOLDOWN_FRAMES;
    aero_set_race_flags(rdram, RACE_FLAG_PAUSABLE);
}

static void quit_race(uint8_t* rdram, recomp_context* ctx) {
    aero_stop_race_audio(rdram, ctx);
    const int32_t players = aero_race_mode(rdram) == RACE_MODE_VERSUS ? 2 : 1;
    for (int32_t player = 0; player < players; ++player) {
        if (aero_race_outcome(rdram, player) == OUTCOME_NONE) {
            MEM_W(FIELD_ELEMENT_W(RACE_OUTCOMES, player), RACE_STATE) = OUTCOME_QUIT;
        }
    }
    aero_apply_race_outcome(rdram, ctx);
}

static void confirm_pause_choice(uint8_t* rdram, recomp_context* ctx) {
    switch (GLOBAL_H(PAUSE_CHOICE)) {
        case PAUSE_CONTINUE: resume_race(rdram, ctx); break;
        case PAUSE_RESTART: request_phase(rdram, ctx, PHASE_SETUP); break;
        case PAUSE_QUIT: quit_race(rdram, ctx); break;
        default: break;
    }
}

static void move_pause_choice(uint8_t* rdram, recomp_context* ctx, int32_t step) {
    if (step != GLOBAL_B(PAUSE_LAST_STEP)) {
        GLOBAL_H(PAUSE_CHOICE) = (int16_t)(GLOBAL_H(PAUSE_CHOICE) + step);
        if (step != 0) aero_play_sound(rdram, ctx, SOUND_MOVE_CURSOR);
        if (!aero_race_offers_retry(rdram) && GLOBAL_H(PAUSE_CHOICE) == PAUSE_RESTART) {
            GLOBAL_H(PAUSE_CHOICE) = (int16_t)(PAUSE_RESTART + step);
        }
        if (GLOBAL_H(PAUSE_CHOICE) >= PAUSE_CHOICES) GLOBAL_H(PAUSE_CHOICE) = PAUSE_CONTINUE;
        if (GLOBAL_H(PAUSE_CHOICE) < 0) GLOBAL_H(PAUSE_CHOICE) = PAUSE_QUIT;
    }
    GLOBAL_B(PAUSE_LAST_STEP) = (int8_t)step;
}

void aero_update_pause_menu(uint8_t* rdram, recomp_context* ctx) {
    enum { STACK_SIZE = 0x28, STICK_THRESHOLD = 30 };
    const gpr player = (int16_t)ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, STACK_SIZE);
    const uint16_t pressed = (uint16_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_pad_pressed), player, 0, 0, 0);
    const int8_t stick = (int8_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_pad_stick_y), player, 0, 0, 0);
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
    const int32_t counter = GLOBAL_W(EXIT_COUNTER);
    if (counter < 0) {
        GLOBAL_W(EXIT_COUNTER) = counter + 1;
    } else {
        request_phase(rdram, ctx, PHASE_SETUP);
        const int abandoned = aero_race_mode(rdram) == RACE_MODE_VERSUS && versus_abandoned(rdram);
        GLOBAL_W(SCENE_REQUESTED) = abandoned ? SCENE_MAIN_MENU : SCENE_AFTER_RACE;
        aero_publish_race_result(rdram, ctx);
    }
    if (MEM_B(RENDER_FADE_OUT, RENDER_STATE) < 0) MEM_B(RENDER_FADE_OUT, RENDER_STATE) = 0;
    ctx->r29 = caller_stack;
}

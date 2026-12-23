#include "aero_audio_list.h"
#include "aero_guest_math.h"
#include "aero_guest_sdk.h"

#define AUDIO_ALLOCATE      AERO_ADDR(0x80065B40u, 0x800665D0u)
#define POST_AUDIO_EVENT    AERO_ADDR(0x8006A27Cu, 0x8006AD0Cu)
#define TAKE_AUDIO_EVENT    AERO_ADDR(0x8006A3A0u, 0x8006AE30u)
#define INIT_EVENT_QUEUE    AERO_ADDR(0x8006A42Cu, 0x8006AEBCu)
#define ADD_SYNTH_PLAYER    AERO_ADDR(0x8006A4A0u, 0x8006AF30u)
#define STOP_VOICE          AERO_ADDR(0x8006A4F0u, 0x8006AF80u)
#define FREE_VOICE          AERO_ADDR(0x8006A570u, 0x8006B000u)
#define SET_VOICE_VOLUME    AERO_ADDR(0x8006A620u, 0x8006B0B0u)
#define SET_VOICE_PITCH     AERO_ADDR(0x8006A6C0u, 0x8006B150u)
#define ALLOCATE_VOICE      AERO_ADDR(0x8006A838u, 0x8006B2C8u)
#define SET_VOICE_EFFECT    AERO_ADDR(0x8006AA70u, 0x8006B500u)
#define SET_INTERRUPT_MASK  AERO_ADDR(0x8006AB10u, 0x8006B5A0u)
#define START_VOICE         AERO_ADDR(0x800711B0u, 0x80071380u)
#define SET_VOICE_PAN       AERO_ADDR(0x80005FE0u, 0x800062B0u)
#define SOUND_EVENT_HANDLER AERO_ADDR(0x80066F9Cu, 0x80067A2Cu)
#define SYNTHESIZER         AERO_GUEST(0x80092E40u, 0x80090D90u)

enum {
    PLAYER_NEXT = 0x00,
    PLAYER_CLIENT = 0x04,
    PLAYER_HANDLER = 0x08,
    PLAYER_EVENTS = 0x14,
    PLAYER_CURRENT_EVENT = 0x28,
    PLAYER_SYNTHESIZER = 0x38,
    PLAYER_TARGET = 0x3C,
    PLAYER_SOUNDS = 0x40,
    PLAYER_SOUND_COUNT = 0x44,
    PLAYER_FRAME_TIME = 0x48,
    PLAYER_NEXT_DELTA = 0x4C,
    PLAYER_TIME = 0x50,

    CONFIG_SOUNDS = 0x00,
    CONFIG_EVENTS = 0x04,
    CONFIG_HEAP = 0x08,

    SOUND_VOICE = 0x00,
    SOUND_RECORD = 0x1C,
    SOUND_PRIORITY = 0x20,
    SOUND_PITCH = 0x24,
    SOUND_STATE = 0x28,
    SOUND_VOLUME = 0x2C,
    SOUND_PAN = 0x2E,
    SOUND_EFFECT = 0x2F,
    SOUND_SIZE = 0x30,

    RECORD_ENVELOPE = 0x00,
    RECORD_WAVE = 0x08,
    RECORD_PAN = 0x0C,
    RECORD_VOLUME = 0x0D,

    ENVELOPE_ATTACK_TIME = 0x00,
    ENVELOPE_DECAY_TIME = 0x04,
    ENVELOPE_RELEASE_TIME = 0x08,
    ENVELOPE_ATTACK_VOLUME = 0x0C,
    ENVELOPE_DECAY_VOLUME = 0x0D,

    EVENT_TYPE = 0x00,
    EVENT_SOUND = 0x04,
    EVENT_VALUE = 0x08,
    EVENT_SIZE = 0x1C,
    QUEUED_SOUND = 0x10,
    QUEUED_DELTA = 0x08,

    EVENT_PLAY = 0,
    EVENT_STOP = 1,
    EVENT_PAN = 2,
    EVENT_VOLUME = 3,
    EVENT_PITCH = 4,
    EVENT_FRAME = 5,
    EVENT_DECAY = 6,
    EVENT_END = 7,
    EVENT_EFFECT = 8,

    STATE_STOPPED = 0,
    STATE_PLAYING = 1,
    STATE_STOPPING = 2,

    PAN_CENTER = 64,
    MIDI_MAX = 127,
    DEFAULT_PRIORITY = 5,
    FRAME_MICROSECONDS = 16000,
    VOLUME_CHANGE_MICROSECONDS = 1000,

    EVENT_FRAME_SIZE = 0x30,
    EVENT_STACK_OFFSET = 0x20,
};

static gpr remove_sound_events(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr sound, int* found) {
    enum { QUEUE_PENDING = 0x08 };
    const gpr mask = aero_guest_result(rdram, ctx, SET_INTERRUPT_MASK, 1, 0, 0, 0);
    gpr event = MEM_W(QUEUE_PENDING, queue);
    *found = event != 0;
    while (event != 0) {
        const gpr next = MEM_W(LIST_NEXT, event);
        if (MEM_W(QUEUED_SOUND, event) == (int32_t)sound) {
            if (next != 0) {
                MEM_W(QUEUED_DELTA, next) =
                    (int32_t)((uint32_t)MEM_W(QUEUED_DELTA, next) + (uint32_t)MEM_W(QUEUED_DELTA, event));
            }
            aero_list_unlink(rdram, event);
            aero_list_insert_after(rdram, event, queue);
        }
        event = next;
    }
    aero_guest_call(rdram, ctx, SET_INTERRUPT_MASK, mask, 0, 0, 0);
    return mask;
}

void aero_remove_sound_events(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    int found;
    ctx->r20 = remove_sound_events(rdram, ctx, ctx->r18, ctx->r19, &found);
    ctx->r16 = 0;
    if (found) ctx->r17 = 0;
    ctx->r29 = caller_stack;
}

static int32_t scaled_time(uint8_t* rdram, gpr envelope, int32_t field, gpr sound) {
    const double time = (double)((float)MEM_W(field, envelope) / aero_guest_load_f32(rdram, sound, SOUND_PITCH));
    return time > (double)INT32_MAX ? INT32_MAX : TRUNC_W_D(time);
}

static int16_t scaled_volume(uint8_t* rdram, gpr envelope, int32_t field, gpr sound) {
    return (int16_t)(MEM_BU(field, envelope) * MEM_H(SOUND_VOLUME, sound) / MIDI_MAX);
}

static uint32_t combined_pan(uint8_t* rdram, gpr sound, gpr record) {
    const int32_t pan = MEM_BU(SOUND_PAN, sound) + MEM_BU(RECORD_PAN, record) - PAN_CENTER;
    return pan < 0 ? 0 : pan > MIDI_MAX ? MIDI_MAX : (uint32_t)pan;
}

static void post_sound_event(uint8_t* rdram, recomp_context* ctx, gpr player, int16_t type, gpr sound, int32_t delay) {
    enum { EVENT = 0xC0 };
    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_H(EVENT_TYPE, event) = type;
    MEM_W(EVENT_SOUND, event) = (int32_t)sound;
    aero_guest_call(rdram, ctx, POST_AUDIO_EVENT, ADD32(player, PLAYER_EVENTS), event, delay, 0);
}

static void play_sound(uint8_t* rdram, recomp_context* ctx, gpr player, gpr sound, gpr record) {
    enum { VOICE_CONFIG = 0xE0, CONFIG_PRIORITY = 0, CONFIG_EFFECT_BUS = 2, CONFIG_FIXED_PITCH = 4 };
    if (MEM_W(SOUND_STATE, sound) != STATE_STOPPED || record == 0) return;
    const gpr config = ADD32(ctx->r29, VOICE_CONFIG);
    MEM_H(CONFIG_PRIORITY, config) = MEM_H(SOUND_PRIORITY, sound);
    MEM_H(CONFIG_EFFECT_BUS, config) = 0;
    MEM_B(CONFIG_FIXED_PITCH, config) = 0;
    aero_guest_call(rdram, ctx, ALLOCATE_VOICE, MEM_W(PLAYER_SYNTHESIZER, player), sound, config, 0);

    const gpr envelope = MEM_W(RECORD_ENVELOPE, record);
    const int16_t volume = scaled_volume(rdram, envelope, ENVELOPE_ATTACK_VOLUME, sound);
    const uint32_t pan = combined_pan(rdram, sound, record);
    const int32_t pitch = MEM_W(SOUND_PITCH, sound);
    const int32_t attack = MEM_W(ENVELOPE_ATTACK_TIME, envelope);
    aero_guest_call(rdram, ctx, START_VOICE, MEM_W(PLAYER_SYNTHESIZER, player), sound, MEM_W(RECORD_WAVE, record), 0);
    MEM_W(SOUND_STATE, sound) = STATE_PLAYING;
    aero_guest_call(rdram, ctx, SET_VOICE_PAN, MEM_W(PLAYER_SYNTHESIZER, player), sound, pan, 0);
    aero_guest_call(rdram, ctx, SET_VOICE_VOLUME, MEM_W(PLAYER_SYNTHESIZER, player), sound, volume, attack);
    aero_guest_call(rdram, ctx, SET_VOICE_PITCH, MEM_W(PLAYER_SYNTHESIZER, player), sound, pitch, 0);
    aero_guest_call(rdram, ctx, SET_VOICE_EFFECT, MEM_W(PLAYER_SYNTHESIZER, player), sound,
                    MEM_BU(SOUND_EFFECT, sound), 0);
    const int32_t delay = scaled_time(rdram, MEM_W(RECORD_ENVELOPE, record), ENVELOPE_ATTACK_TIME, sound);
    post_sound_event(rdram, ctx, player, EVENT_DECAY, sound, delay);
}

static void end_sound(uint8_t* rdram, recomp_context* ctx, gpr player, gpr sound) {
    aero_guest_call(rdram, ctx, STOP_VOICE, MEM_W(PLAYER_SYNTHESIZER, player), sound, 0, 0);
    aero_guest_call(rdram, ctx, FREE_VOICE, MEM_W(PLAYER_SYNTHESIZER, player), sound, 0, 0);
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    int found;
    remove_sound_events(rdram, ctx, ADD32(player, PLAYER_EVENTS), sound, &found);
    ctx->r29 = caller_stack;
    MEM_W(SOUND_STATE, sound) = STATE_STOPPED;
}

static void stop_sound(uint8_t* rdram, recomp_context* ctx, gpr player, gpr sound, gpr record) {
    if (MEM_W(SOUND_STATE, sound) != STATE_PLAYING || record == 0) return;
    const int32_t release = scaled_time(rdram, MEM_W(RECORD_ENVELOPE, record), ENVELOPE_RELEASE_TIME, sound);
    aero_guest_call(rdram, ctx, SET_VOICE_VOLUME, MEM_W(PLAYER_SYNTHESIZER, player), sound, 0, release);
    if (release == 0) {
        end_sound(rdram, ctx, player, sound);
        return;
    }
    post_sound_event(rdram, ctx, player, EVENT_END, sound, release);
    MEM_W(SOUND_STATE, sound) = STATE_STOPPING;
}

static void decay_sound(uint8_t* rdram, recomp_context* ctx, gpr player, gpr sound, gpr record) {
    const gpr envelope = MEM_W(RECORD_ENVELOPE, record);
    if (MEM_W(ENVELOPE_DECAY_TIME, envelope) == -1) return;
    const int16_t volume = scaled_volume(rdram, envelope, ENVELOPE_DECAY_VOLUME, sound);
    const int32_t decay = scaled_time(rdram, envelope, ENVELOPE_DECAY_TIME, sound);
    aero_guest_call(rdram, ctx, SET_VOICE_VOLUME, MEM_W(PLAYER_SYNTHESIZER, player), sound, volume, decay);
    post_sound_event(rdram, ctx, player, EVENT_STOP, sound, decay);
}

static void change_sound_volume(uint8_t* rdram, recomp_context* ctx, gpr player, gpr sound, gpr record) {
    MEM_H(SOUND_VOLUME, sound) = MEM_H(PLAYER_CURRENT_EVENT + EVENT_VALUE, player);
    if (MEM_W(SOUND_STATE, sound) != STATE_PLAYING || record == 0) return;
    const int16_t volume = scaled_volume(rdram, MEM_W(RECORD_ENVELOPE, record), ENVELOPE_DECAY_VOLUME, sound);
    aero_guest_call(rdram, ctx, SET_VOICE_VOLUME, MEM_W(PLAYER_SYNTHESIZER, player), sound, volume,
                    VOLUME_CHANGE_MICROSECONDS);
}

static void change_sound_pitch(uint8_t* rdram, recomp_context* ctx, gpr player, gpr sound) {
    const float pitch = aero_guest_load_f32(rdram, player, PLAYER_CURRENT_EVENT + EVENT_VALUE);
    aero_guest_store_f32(rdram, sound, SOUND_PITCH, (double)pitch < 0.0001 ? 0.0001f : pitch);
    if (MEM_W(SOUND_STATE, sound) != STATE_PLAYING) return;
    aero_guest_call(rdram, ctx, SET_VOICE_PITCH, MEM_W(PLAYER_SYNTHESIZER, player), sound, MEM_W(SOUND_PITCH, sound), 0);
}

static void handle_sound_event(uint8_t* rdram, recomp_context* ctx, gpr player) {
    const gpr sound = MEM_W(PLAYER_CURRENT_EVENT + EVENT_SOUND, player);
    const gpr record = MEM_W(SOUND_RECORD, sound);
    const gpr value = ADD32(player, PLAYER_CURRENT_EVENT + EVENT_VALUE);
    switch (MEM_H(PLAYER_CURRENT_EVENT, player)) {
        case EVENT_PLAY: play_sound(rdram, ctx, player, sound, record); break;
        case EVENT_STOP: stop_sound(rdram, ctx, player, sound, record); break;
        case EVENT_DECAY: decay_sound(rdram, ctx, player, sound, record); break;
        case EVENT_END: end_sound(rdram, ctx, player, sound); break;
        case EVENT_VOLUME: change_sound_volume(rdram, ctx, player, sound, record); break;
        case EVENT_PITCH: change_sound_pitch(rdram, ctx, player, sound); break;
        case EVENT_PAN:
            MEM_B(SOUND_PAN, sound) = (int8_t)MEM_BU(0, value);
            if (MEM_W(SOUND_STATE, sound) != STATE_PLAYING || record == 0) break;
            aero_guest_call(rdram, ctx, SET_VOICE_PAN, MEM_W(PLAYER_SYNTHESIZER, player), sound,
                            combined_pan(rdram, sound, record), 0);
            break;
        case EVENT_EFFECT:
            MEM_B(SOUND_EFFECT, sound) = (int8_t)MEM_BU(0, value);
            if (MEM_W(SOUND_STATE, sound) != STATE_PLAYING) break;
            aero_guest_call(rdram, ctx, SET_VOICE_EFFECT, MEM_W(PLAYER_SYNTHESIZER, player), sound,
                            MEM_BU(SOUND_EFFECT, sound), 0);
            break;
        default: break;
    }
}

void aero_run_sound_player(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x108, FRAME_EVENT = 0xF4 };
    const gpr player = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr events = ADD32(player, PLAYER_EVENTS);
    int32_t delta;
    do {
        if (MEM_H(PLAYER_CURRENT_EVENT, player) == EVENT_FRAME) {
            const gpr event = ADD32(ctx->r29, FRAME_EVENT);
            MEM_H(EVENT_TYPE, event) = EVENT_FRAME;
            aero_guest_call(rdram, ctx, POST_AUDIO_EVENT, events, event, MEM_W(PLAYER_FRAME_TIME, player), 0);
        } else {
            handle_sound_event(rdram, ctx, player);
        }
        delta = (int32_t)aero_guest_result(rdram, ctx, TAKE_AUDIO_EVENT, events, ADD32(player, PLAYER_CURRENT_EVENT), 0, 0);
        MEM_W(PLAYER_NEXT_DELTA, player) = delta;
    } while (delta == 0);
    MEM_W(PLAYER_TIME, player) = (int32_t)((uint32_t)MEM_W(PLAYER_TIME, player) + (uint32_t)delta);
    ctx->r29 = caller_stack;
}

static gpr allocate_records(uint8_t* rdram, recomp_context* ctx, gpr heap, int32_t bytes) {
    MEM_W(0x10, ctx->r29) = bytes;
    return aero_guest_result(rdram, ctx, AUDIO_ALLOCATE, 0, 0, heap, 1);
}

void aero_create_sound_player(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x48, EVENT = 0x34 };
    const gpr player = ctx->r4;
    const gpr config = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr events = ADD32(player, PLAYER_EVENTS);
    MEM_W(PLAYER_TARGET, player) = -1;
    MEM_W(PLAYER_FRAME_TIME, player) = FRAME_MICROSECONDS;
    MEM_W(PLAYER_SOUND_COUNT, player) = MEM_W(CONFIG_SOUNDS, config);

    const gpr sounds = allocate_records(rdram, ctx, MEM_W(CONFIG_HEAP, config), MEM_W(CONFIG_SOUNDS, config) * SOUND_SIZE);
    MEM_W(PLAYER_SOUNDS, player) = (int32_t)sounds;
    for (uint32_t i = 0; i < (uint32_t)MEM_W(CONFIG_SOUNDS, config); ++i) {
        MEM_W(SOUND_RECORD, ADD32(sounds, i * SOUND_SIZE)) = 0;
    }
    const gpr queued = allocate_records(rdram, ctx, MEM_W(CONFIG_HEAP, config), MEM_W(CONFIG_EVENTS, config) * EVENT_SIZE);
    aero_guest_call(rdram, ctx, INIT_EVENT_QUEUE, events, queued, MEM_W(CONFIG_EVENTS, config), 0);

    const gpr synthesizer = MEM_W(0, SYNTHESIZER);
    MEM_W(PLAYER_NEXT, player) = 0;
    MEM_W(PLAYER_HANDLER, player) = (int32_t)SOUND_EVENT_HANDLER;
    MEM_W(PLAYER_CLIENT, player) = (int32_t)player;
    MEM_W(PLAYER_SYNTHESIZER, player) = (int32_t)synthesizer;
    aero_guest_call(rdram, ctx, ADD_SYNTH_PLAYER, synthesizer, player, 0, 0);

    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_H(EVENT_TYPE, event) = EVENT_FRAME;
    aero_guest_call(rdram, ctx, POST_AUDIO_EVENT, events, event, MEM_W(PLAYER_FRAME_TIME, player), 0);
    MEM_W(PLAYER_NEXT_DELTA, player) =
        (int32_t)aero_guest_result(rdram, ctx, TAKE_AUDIO_EVENT, events, ADD32(player, PLAYER_CURRENT_EVENT), 0, 0);
    ctx->r29 = caller_stack;
}

void aero_allocate_sound(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    const gpr record = ctx->r5;
    const int32_t count = MEM_W(PLAYER_SOUND_COUNT, player);
    const gpr sounds = MEM_W(PLAYER_SOUNDS, player);
    for (int16_t i = 0; i < count; ++i) {
        const gpr sound = ADD32(sounds, i * SOUND_SIZE);
        if (MEM_W(SOUND_RECORD, sound) != 0) continue;
        MEM_W(SOUND_RECORD, sound) = (int32_t)record;
        MEM_H(SOUND_PRIORITY, sound) = DEFAULT_PRIORITY;
        MEM_W(SOUND_STATE, sound) = STATE_STOPPED;
        MEM_B(SOUND_PAN, sound) = PAN_CENTER;
        MEM_B(SOUND_EFFECT, sound) = 0;
        aero_guest_store_f32(rdram, sound, SOUND_PITCH, 1.0f);
        MEM_H(SOUND_VOLUME, sound) = (int16_t)(MEM_BU(RECORD_VOLUME, record) * INT16_MAX / MIDI_MAX);
        ctx->r2 = i;
        return;
    }
    ctx->r2 = (gpr)(int64_t)-1;
}

static gpr sound_at(uint8_t* rdram, gpr player, int32_t index) {
    return ADD32(MEM_W(PLAYER_SOUNDS, player), (uint32_t)index * SOUND_SIZE);
}

static gpr target_sound(uint8_t* rdram, gpr player) {
    return sound_at(rdram, player, MEM_W(PLAYER_TARGET, player));
}

void aero_select_sound(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(PLAYER_TARGET, ctx->r4) = (int16_t)ctx->r5;
}

static gpr begin_target_event(uint8_t* rdram, recomp_context* ctx, gpr player, int16_t type) {
    ctx->r29 = ADD32(ctx->r29, -EVENT_FRAME_SIZE);
    const gpr event = ADD32(ctx->r29, EVENT_STACK_OFFSET);
    MEM_H(EVENT_TYPE, event) = type;
    MEM_W(EVENT_SOUND, event) = (int32_t)target_sound(rdram, player);
    return event;
}

static void post_target_event(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    aero_guest_call(rdram, ctx, POST_AUDIO_EVENT, ADD32(player, PLAYER_EVENTS), event, 0, 0);
    ctx->r29 = ADD32(ctx->r29, EVENT_FRAME_SIZE);
}

void aero_set_sound_volume(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    const gpr event = begin_target_event(rdram, ctx, player, EVENT_VOLUME);
    MEM_H(EVENT_VALUE, event) = (int16_t)ctx->r5;
    post_target_event(rdram, ctx, player, event);
}

void aero_set_sound_pan(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    const gpr event = begin_target_event(rdram, ctx, player, EVENT_PAN);
    MEM_B(EVENT_VALUE, event) = (int8_t)ctx->r5;
    post_target_event(rdram, ctx, player, event);
}

void aero_set_sound_effect(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    const gpr event = begin_target_event(rdram, ctx, player, EVENT_EFFECT);
    MEM_B(EVENT_VALUE, event) = (int8_t)ctx->r5;
    post_target_event(rdram, ctx, player, event);
}

void aero_set_sound_pitch(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    const gpr event = begin_target_event(rdram, ctx, player, EVENT_PITCH);
    MEM_W(EVENT_VALUE, event) = (int32_t)ctx->r5;
    post_target_event(rdram, ctx, player, event);
}

void aero_stop_target_sound(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    post_target_event(rdram, ctx, player, begin_target_event(rdram, ctx, player, EVENT_STOP));
}

void aero_play_target_sound(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    if (MEM_W(SOUND_STATE, target_sound(rdram, player)) != STATE_STOPPED) return;
    post_target_event(rdram, ctx, player, begin_target_event(rdram, ctx, player, EVENT_PLAY));
}

void aero_target_sound_state(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = MEM_W(SOUND_STATE, target_sound(rdram, ctx->r4));
}

void aero_release_sound(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    const int16_t index = (int16_t)ctx->r5;
    const gpr sound = sound_at(rdram, player, index);
    if (MEM_W(SOUND_STATE, sound) != STATE_STOPPED) return;
    MEM_W(SOUND_RECORD, sound) = 0;
    if (MEM_W(PLAYER_TARGET, player) == index) MEM_W(PLAYER_TARGET, player) = -1;
}

#include "aero_libaudio.h"

enum {
    VOLUME_CHANGE_MICROSECONDS = 1000,
    HOLD_UNTIL_STOPPED = -1,
    NO_SOUND = -1,

    EVENT_FRAME_SIZE = 0x30,
    EVENT_STACK_OFFSET = 0x20,
};

static void remove_sound_events(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr state) {
    const gpr mask = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), OS_IM_NONE, 0, 0, 0);
    gpr event = MEM_W(EVENT_QUEUE_PENDING_EVENTS, queue);
    while (event != 0) {
        const gpr next = MEM_W(LIST_NEXT, event);
        if (MEM_W(QUEUED_EVENT + SOUND_EVENT_SOUND_STATE, event) == (int32_t)state)
            aero_queue_discard(rdram, queue, event);
        event = next;
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), mask, 0, 0, 0);
}

void aero_remove_sound_events(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    remove_sound_events(rdram, ctx, ctx->r18, ctx->r19);
    ctx->r29 = caller_stack;
}

static int32_t scaled_time(uint8_t* rdram, gpr envelope, int32_t field, gpr state) {
    const double time = (double)((float)MEM_W(field, envelope) / aero_guest_load_f32(rdram, state, SOUND_STATE_PITCH));
    return time > (double)INT32_MAX ? INT32_MAX : TRUNC_W_D(time);
}

static int16_t scaled_volume(uint8_t* rdram, gpr envelope, int32_t field, gpr state) {
    return (int16_t)(MEM_BU(field, envelope) * MEM_H(SOUND_STATE_VOLUME, state) / MIDI_VALUE_MAXIMUM);
}

static uint32_t combined_pan(uint8_t* rdram, gpr state, gpr sound) {
    const int32_t pan = MEM_BU(SOUND_STATE_PAN, state) + MEM_BU(SOUND_SAMPLE_PAN, sound) - MIDI_VALUE_CENTER;
    return pan < 0 ? 0 : pan > MIDI_VALUE_MAXIMUM ? MIDI_VALUE_MAXIMUM : (uint32_t)pan;
}

static void post_sound_event(uint8_t* rdram, recomp_context* ctx, gpr player, int16_t type, gpr state, int32_t delay) {
    enum { EVENT = 0xC0 };
    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_H(EVENT_TYPE, event) = type;
    MEM_W(SOUND_EVENT_SOUND_STATE, event) = (int32_t)state;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_post_audio_event), ADD32(player, SNDPLAYER_EVENT_QUEUE), event, delay,
                    0);
}

static void play_sound(uint8_t* rdram, recomp_context* ctx, gpr player, gpr state, gpr sound) {
    enum { VOICE_CONFIG = 0xE0 };
    if (MEM_W(SOUND_STATE_PLAYBACK, state) != PLAYBACK_STOPPED || sound == 0) return;
    const gpr config = ADD32(ctx->r29, VOICE_CONFIG);
    MEM_H(VOICE_CONFIG_PRIORITY, config) = MEM_H(SOUND_STATE_PRIORITY, state);
    MEM_H(VOICE_CONFIG_EFFECT_BUS, config) = 0;
    MEM_B(VOICE_CONFIG_UNITY_PITCH, config) = 0;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_allocate_voice), MEM_W(SNDPLAYER_SYNTHESIZER, player), state, config,
                    0);

    const gpr envelope = MEM_W(SOUND_ENVELOPE, sound);
    const int16_t volume = scaled_volume(rdram, envelope, ENVELOPE_ATTACK_VOLUME, state);
    const uint32_t pan = combined_pan(rdram, state, sound);
    const int32_t pitch = MEM_W(SOUND_STATE_PITCH, state);
    const int32_t attack = MEM_W(ENVELOPE_ATTACK_TIME, envelope);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_start_voice_wave), MEM_W(SNDPLAYER_SYNTHESIZER, player), state,
                    MEM_W(SOUND_WAVE_TABLE, sound), 0);
    MEM_W(SOUND_STATE_PLAYBACK, state) = PLAYBACK_PLAYING;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_pan), MEM_W(SNDPLAYER_SYNTHESIZER, player), state, pan, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_volume), MEM_W(SNDPLAYER_SYNTHESIZER, player), state, volume,
                    attack);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_pitch), MEM_W(SNDPLAYER_SYNTHESIZER, player), state, pitch,
                    0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_effect), MEM_W(SNDPLAYER_SYNTHESIZER, player), state,
                    MEM_BU(SOUND_STATE_EFFECT_MIX, state), 0);
    const int32_t delay = scaled_time(rdram, MEM_W(SOUND_ENVELOPE, sound), ENVELOPE_ATTACK_TIME, state);
    post_sound_event(rdram, ctx, player, SOUND_EVENT_DECAY, state, delay);
}

static void end_sound(uint8_t* rdram, recomp_context* ctx, gpr player, gpr state) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_stop_voice), MEM_W(SNDPLAYER_SYNTHESIZER, player), state, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_free_voice), MEM_W(SNDPLAYER_SYNTHESIZER, player), state, 0, 0);
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    remove_sound_events(rdram, ctx, ADD32(player, SNDPLAYER_EVENT_QUEUE), state);
    ctx->r29 = caller_stack;
    MEM_W(SOUND_STATE_PLAYBACK, state) = PLAYBACK_STOPPED;
}

static void stop_sound(uint8_t* rdram, recomp_context* ctx, gpr player, gpr state, gpr sound) {
    if (MEM_W(SOUND_STATE_PLAYBACK, state) != PLAYBACK_PLAYING || sound == 0) return;
    const int32_t release = scaled_time(rdram, MEM_W(SOUND_ENVELOPE, sound), ENVELOPE_RELEASE_TIME, state);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_volume), MEM_W(SNDPLAYER_SYNTHESIZER, player), state, 0,
                    release);
    if (release == 0) {
        end_sound(rdram, ctx, player, state);
        return;
    }
    post_sound_event(rdram, ctx, player, SOUND_EVENT_END, state, release);
    MEM_W(SOUND_STATE_PLAYBACK, state) = PLAYBACK_STOPPING;
}

static void decay_sound(uint8_t* rdram, recomp_context* ctx, gpr player, gpr state, gpr sound) {
    const gpr envelope = MEM_W(SOUND_ENVELOPE, sound);
    if (MEM_W(ENVELOPE_DECAY_TIME, envelope) == HOLD_UNTIL_STOPPED) return;
    const int16_t volume = scaled_volume(rdram, envelope, ENVELOPE_DECAY_VOLUME, state);
    const int32_t decay = scaled_time(rdram, envelope, ENVELOPE_DECAY_TIME, state);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_volume), MEM_W(SNDPLAYER_SYNTHESIZER, player), state, volume,
                    decay);
    post_sound_event(rdram, ctx, player, SOUND_EVENT_STOP, state, decay);
}

static void change_sound_volume(uint8_t* rdram, recomp_context* ctx, gpr player, gpr state, gpr sound) {
    MEM_H(SOUND_STATE_VOLUME, state) = MEM_H(SNDPLAYER_NEXT_EVENT + SOUND_EVENT_VALUE, player);
    if (MEM_W(SOUND_STATE_PLAYBACK, state) != PLAYBACK_PLAYING || sound == 0) return;
    const int16_t volume = scaled_volume(rdram, MEM_W(SOUND_ENVELOPE, sound), ENVELOPE_DECAY_VOLUME, state);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_volume), MEM_W(SNDPLAYER_SYNTHESIZER, player), state, volume,
                    VOLUME_CHANGE_MICROSECONDS);
}

static void change_sound_pitch(uint8_t* rdram, recomp_context* ctx, gpr player, gpr state) {
    const float pitch = aero_guest_load_f32(rdram, player, SNDPLAYER_NEXT_EVENT + SOUND_EVENT_VALUE);
    aero_guest_store_f32(rdram, state, SOUND_STATE_PITCH, (double)pitch < 0.0001 ? 0.0001f : pitch);
    if (MEM_W(SOUND_STATE_PLAYBACK, state) != PLAYBACK_PLAYING) return;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_pitch), MEM_W(SNDPLAYER_SYNTHESIZER, player), state,
                    MEM_W(SOUND_STATE_PITCH, state), 0);
}

static void handle_sound_event(uint8_t* rdram, recomp_context* ctx, gpr player) {
    const gpr state = MEM_W(SNDPLAYER_NEXT_EVENT + SOUND_EVENT_SOUND_STATE, player);
    const gpr sound = MEM_W(SOUND_STATE_SOUND, state);
    const gpr value = ADD32(player, SNDPLAYER_NEXT_EVENT + SOUND_EVENT_VALUE);
    switch (MEM_H(SNDPLAYER_NEXT_EVENT, player)) {
        case SOUND_EVENT_PLAY: play_sound(rdram, ctx, player, state, sound); break;
        case SOUND_EVENT_STOP: stop_sound(rdram, ctx, player, state, sound); break;
        case SOUND_EVENT_DECAY: decay_sound(rdram, ctx, player, state, sound); break;
        case SOUND_EVENT_END: end_sound(rdram, ctx, player, state); break;
        case SOUND_EVENT_VOLUME: change_sound_volume(rdram, ctx, player, state, sound); break;
        case SOUND_EVENT_PITCH: change_sound_pitch(rdram, ctx, player, state); break;
        case SOUND_EVENT_PAN:
            MEM_B(SOUND_STATE_PAN, state) = (int8_t)POINTEE_BU(value);
            if (MEM_W(SOUND_STATE_PLAYBACK, state) != PLAYBACK_PLAYING || sound == 0) break;
            aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_pan), MEM_W(SNDPLAYER_SYNTHESIZER, player), state,
                            combined_pan(rdram, state, sound), 0);
            break;
        case SOUND_EVENT_EFFECT_MIX:
            MEM_B(SOUND_STATE_EFFECT_MIX, state) = (int8_t)POINTEE_BU(value);
            if (MEM_W(SOUND_STATE_PLAYBACK, state) != PLAYBACK_PLAYING) break;
            aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_effect), MEM_W(SNDPLAYER_SYNTHESIZER, player), state,
                            MEM_BU(SOUND_STATE_EFFECT_MIX, state), 0);
            break;
        default: break;
    }
}

void aero_run_sound_player(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x108, API_EVENT = 0xF4 };
    const gpr player = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr events = ADD32(player, SNDPLAYER_EVENT_QUEUE);
    int32_t delta;
    do {
        if (MEM_H(SNDPLAYER_NEXT_EVENT, player) == SOUND_EVENT_API) {
            const gpr event = ADD32(ctx->r29, API_EVENT);
            MEM_H(EVENT_TYPE, event) = SOUND_EVENT_API;
            aero_guest_call(rdram, ctx, AERO_ENTRY(aero_post_audio_event), events, event,
                            MEM_W(SNDPLAYER_FRAME_TIME, player), 0);
        } else {
            handle_sound_event(rdram, ctx, player);
        }
        delta = (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_take_audio_event), events,
                                           ADD32(player, SNDPLAYER_NEXT_EVENT), 0, 0);
        MEM_W(SNDPLAYER_NEXT_DELTA, player) = delta;
    } while (delta == 0);
    MEM_W(SNDPLAYER_CURRENT_TIME, player) =
        (int32_t)((uint32_t)MEM_W(SNDPLAYER_CURRENT_TIME, player) + (uint32_t)delta);
    ctx->r29 = caller_stack;
}

void aero_create_sound_player(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x48, EVENT = 0x34 };
    const gpr player = ctx->r4;
    const gpr config = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr events = ADD32(player, SNDPLAYER_EVENT_QUEUE);
    MEM_W(SNDPLAYER_TARGET, player) = NO_SOUND;
    MEM_W(SNDPLAYER_FRAME_TIME, player) = MICROSECONDS_PER_FRAME;
    MEM_W(SNDPLAYER_MAXIMUM_SOUNDS, player) = MEM_W(SNDPLAYER_CONFIG_MAXIMUM_SOUNDS, config);

    const gpr states = aero_audio_allocate(rdram, ctx, MEM_W(SNDPLAYER_CONFIG_HEAP, config), 1,
                                           MEM_W(SNDPLAYER_CONFIG_MAXIMUM_SOUNDS, config) * SOUND_STATE_SIZE);
    MEM_W(SNDPLAYER_SOUND_STATES, player) = (int32_t)states;
    for (uint32_t i = 0; i < (uint32_t)MEM_W(SNDPLAYER_CONFIG_MAXIMUM_SOUNDS, config); ++i) {
        MEM_W(SOUND_STATE_SOUND, ADD32(states, i * SOUND_STATE_SIZE)) = 0;
    }
    const gpr queued = aero_audio_allocate(rdram, ctx, MEM_W(SNDPLAYER_CONFIG_HEAP, config), 1,
                                           MEM_W(SNDPLAYER_CONFIG_MAXIMUM_EVENTS, config) * QUEUED_EVENT_SIZE);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_audio_events), events, queued,
                    MEM_W(SNDPLAYER_CONFIG_MAXIMUM_EVENTS, config), 0);

    const gpr synthesizer = GLOBAL_W(SYNTHESIZER);
    MEM_W(PLAYER_NEXT, player) = 0;
    MEM_W(PLAYER_HANDLER, player) = (int32_t)AERO_ENTRY(aero_run_sound_player);
    MEM_W(PLAYER_CLIENT_DATA, player) = (int32_t)player;
    MEM_W(SNDPLAYER_SYNTHESIZER, player) = (int32_t)synthesizer;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_add_synth_player), synthesizer, player, 0, 0);

    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_H(EVENT_TYPE, event) = SOUND_EVENT_API;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_post_audio_event), events, event, MEM_W(SNDPLAYER_FRAME_TIME, player),
                    0);
    MEM_W(SNDPLAYER_NEXT_DELTA, player) = (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_take_audio_event),
                                                                     events, ADD32(player, SNDPLAYER_NEXT_EVENT), 0, 0);
    ctx->r29 = caller_stack;
}

void aero_allocate_sound(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    const gpr sound = ctx->r5;
    const int32_t count = MEM_W(SNDPLAYER_MAXIMUM_SOUNDS, player);
    const gpr states = MEM_W(SNDPLAYER_SOUND_STATES, player);
    for (int16_t i = 0; i < count; ++i) {
        const gpr state = ADD32(states, i * SOUND_STATE_SIZE);
        if (MEM_W(SOUND_STATE_SOUND, state) != 0) continue;
        MEM_W(SOUND_STATE_SOUND, state) = (int32_t)sound;
        MEM_H(SOUND_STATE_PRIORITY, state) = DEFAULT_PRIORITY;
        MEM_W(SOUND_STATE_PLAYBACK, state) = PLAYBACK_STOPPED;
        MEM_B(SOUND_STATE_PAN, state) = MIDI_VALUE_CENTER;
        MEM_B(SOUND_STATE_EFFECT_MIX, state) = 0;
        aero_guest_store_f32(rdram, state, SOUND_STATE_PITCH, 1.0f);
        MEM_H(SOUND_STATE_VOLUME, state) =
            (int16_t)(MEM_BU(SOUND_SAMPLE_VOLUME, sound) * INT16_MAX / MIDI_VALUE_MAXIMUM);
        ctx->r2 = i;
        return;
    }
    ctx->r2 = (gpr)(int64_t)NO_SOUND;
}

static gpr sound_at(uint8_t* rdram, gpr player, int32_t index) {
    return ADD32(MEM_W(SNDPLAYER_SOUND_STATES, player), (uint32_t)index * SOUND_STATE_SIZE);
}

static gpr target_sound(uint8_t* rdram, gpr player) {
    return sound_at(rdram, player, MEM_W(SNDPLAYER_TARGET, player));
}

void aero_select_sound(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(SNDPLAYER_TARGET, ctx->r4) = (int16_t)ctx->r5;
}

static gpr begin_target_event(uint8_t* rdram, recomp_context* ctx, gpr player, int16_t type) {
    ctx->r29 = ADD32(ctx->r29, -EVENT_FRAME_SIZE);
    const gpr event = ADD32(ctx->r29, EVENT_STACK_OFFSET);
    MEM_H(EVENT_TYPE, event) = type;
    MEM_W(SOUND_EVENT_SOUND_STATE, event) = (int32_t)target_sound(rdram, player);
    return event;
}

static void post_target_event(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_post_audio_event), ADD32(player, SNDPLAYER_EVENT_QUEUE), event, 0, 0);
    ctx->r29 = ADD32(ctx->r29, EVENT_FRAME_SIZE);
}

void aero_set_sound_volume(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    const gpr event = begin_target_event(rdram, ctx, player, SOUND_EVENT_VOLUME);
    MEM_H(SOUND_EVENT_VALUE, event) = (int16_t)ctx->r5;
    post_target_event(rdram, ctx, player, event);
}

void aero_set_sound_pan(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    const gpr event = begin_target_event(rdram, ctx, player, SOUND_EVENT_PAN);
    MEM_B(SOUND_EVENT_VALUE, event) = (int8_t)ctx->r5;
    post_target_event(rdram, ctx, player, event);
}

void aero_set_sound_effect(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    const gpr event = begin_target_event(rdram, ctx, player, SOUND_EVENT_EFFECT_MIX);
    MEM_B(SOUND_EVENT_VALUE, event) = (int8_t)ctx->r5;
    post_target_event(rdram, ctx, player, event);
}

void aero_set_sound_pitch(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    const gpr event = begin_target_event(rdram, ctx, player, SOUND_EVENT_PITCH);
    MEM_W(SOUND_EVENT_VALUE, event) = (int32_t)ctx->r5;
    post_target_event(rdram, ctx, player, event);
}

void aero_stop_target_sound(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    post_target_event(rdram, ctx, player, begin_target_event(rdram, ctx, player, SOUND_EVENT_STOP));
}

void aero_play_target_sound(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    if (MEM_W(SOUND_STATE_PLAYBACK, target_sound(rdram, player)) != PLAYBACK_STOPPED) return;
    post_target_event(rdram, ctx, player, begin_target_event(rdram, ctx, player, SOUND_EVENT_PLAY));
}

void aero_target_sound_state(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = MEM_W(SOUND_STATE_PLAYBACK, target_sound(rdram, ctx->r4));
}

void aero_release_sound(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    const int16_t index = (int16_t)ctx->r5;
    const gpr state = sound_at(rdram, player, index);
    if (MEM_W(SOUND_STATE_PLAYBACK, state) != PLAYBACK_STOPPED) return;
    MEM_W(SOUND_STATE_SOUND, state) = 0;
    if (MEM_W(SNDPLAYER_TARGET, player) == index) MEM_W(SNDPLAYER_TARGET, player) = NO_SOUND;
}

void aero_sound_event_hook_1(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }
void aero_sound_event_hook_2(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }

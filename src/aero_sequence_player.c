#include "aero_libaudio.h"

enum {
    PERCUSSION_CHANNEL = 9,
    DEFAULT_BEND_RANGE = 200,
    LATE_ENVELOPE_MICROSECONDS = 1000,
    LOOP_FOREVER = -1,
};

static gpr channel_state(uint8_t* rdram, gpr player, uint32_t channel) {
    return ADD32(MEM_W(SEQPLAYER_CHANNELS, player), channel * CHANNEL_SIZE);
}

static gpr note_channel(uint8_t* rdram, gpr player, gpr note) {
    return channel_state(rdram, player, MEM_BU(NOTE_CHANNEL, note));
}

static void set_channel_instrument(uint8_t* rdram, gpr player, gpr instrument, uint32_t channel) {
    MEM_W(CHANNEL_INSTRUMENT, channel_state(rdram, player, channel)) = (int32_t)instrument;
    MEM_B(CHANNEL_PAN, channel_state(rdram, player, channel)) = (int8_t)MEM_BU(INSTRUMENT_PAN, instrument);
    MEM_B(CHANNEL_VOLUME, channel_state(rdram, player, channel)) = (int8_t)MEM_BU(INSTRUMENT_VOLUME, instrument);
    MEM_B(CHANNEL_PRIORITY, channel_state(rdram, player, channel)) = (int8_t)MEM_BU(INSTRUMENT_PRIORITY, instrument);
    MEM_H(CHANNEL_BEND_RANGE, channel_state(rdram, player, channel)) = MEM_H(INSTRUMENT_BEND_RANGE, instrument);
}

static void reset_channel(uint8_t* rdram, gpr player, uint32_t channel) {
    MEM_B(CHANNEL_EFFECT_ID, channel_state(rdram, player, channel)) = 0;
    MEM_B(CHANNEL_EFFECT_MIX, channel_state(rdram, player, channel)) = 0;
    MEM_B(CHANNEL_PAN, channel_state(rdram, player, channel)) = MIDI_VALUE_CENTER;
    MEM_B(CHANNEL_VOLUME, channel_state(rdram, player, channel)) = MIDI_VALUE_MAXIMUM;
    MEM_B(CHANNEL_PRIORITY, channel_state(rdram, player, channel)) = DEFAULT_PRIORITY;
    MEM_B(CHANNEL_SUSTAIN, channel_state(rdram, player, channel)) = 0;
    MEM_H(CHANNEL_BEND_RANGE, channel_state(rdram, player, channel)) = DEFAULT_BEND_RANGE;
    aero_guest_store_f32(rdram, channel_state(rdram, player, channel), CHANNEL_PITCH_BEND, 1.0f);
}

static void load_bank(uint8_t* rdram, gpr player, gpr bank) {
    gpr slot = ADD32(bank, BANK_INSTRUMENTS);
    while (POINTEE_W(slot) == 0) slot = ADD32(slot, POINTER_BYTES);
    const gpr instrument = POINTEE_W(slot);
    uint32_t channel = 0;
    for (; channel < MEM_BU(SEQPLAYER_MAXIMUM_CHANNELS, player); ++channel) {
        reset_channel(rdram, player, channel);
        set_channel_instrument(rdram, player, instrument, channel);
    }
    if (MEM_W(BANK_PERCUSSION, bank) != 0) {
        reset_channel(rdram, player, channel);
        set_channel_instrument(rdram, player, MEM_W(BANK_PERCUSSION, bank), PERCUSSION_CHANNEL);
    }
}

void aero_set_channel_instrument(uint8_t* rdram, recomp_context* ctx) {
    set_channel_instrument(rdram, ctx->r4, ctx->r5, (uint32_t)ctx->r6);
}

void aero_reset_channel(uint8_t* rdram, recomp_context* ctx) { reset_channel(rdram, ctx->r4, (uint32_t)ctx->r5); }
void aero_load_player_bank(uint8_t* rdram, recomp_context* ctx) { load_bank(rdram, ctx->r4, ctx->r5); }

void aero_clear_channels(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    for (uint32_t channel = 0; channel < MEM_BU(SEQPLAYER_MAXIMUM_CHANNELS, player); ++channel) {
        MEM_W(CHANNEL_INSTRUMENT, channel_state(rdram, player, channel)) = 0;
        reset_channel(rdram, player, channel);
    }
}

static int32_t envelope_remaining(uint8_t* rdram, gpr note, int32_t now) {
    const int32_t remaining = (int32_t)((uint32_t)MEM_W(NOTE_ENVELOPE_END_TIME, note) - (uint32_t)now);
    return remaining < 0 ? LATE_ENVELOPE_MICROSECONDS : remaining;
}

void aero_envelope_remaining(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = envelope_remaining(rdram, ctx->r4, (int32_t)ctx->r5);
}

static int16_t note_volume(uint8_t* rdram, gpr note, gpr player) {
    const uint32_t gain = (uint32_t)MEM_BU(NOTE_TREMOLO, note) * MEM_BU(NOTE_VELOCITY, note) *
                              MEM_BU(NOTE_ENVELOPE_GAIN, note) >> 6;
    const int32_t mix =
        (int32_t)(MEM_BU(CHANNEL_VOLUME, note_channel(rdram, player, note)) *
                  MEM_BU(SOUND_SAMPLE_VOLUME, MEM_W(NOTE_SOUND, note)) * MEM_H(SEQPLAYER_VOLUME, player)) >>
        14;
    return (int16_t)(gain * (uint32_t)mix >> 15);
}

static uint32_t note_pan(uint8_t* rdram, gpr note, gpr player) {
    const int32_t pan = MEM_BU(CHANNEL_PAN, note_channel(rdram, player, note)) +
                        MEM_BU(SOUND_SAMPLE_PAN, MEM_W(NOTE_SOUND, note)) - MIDI_VALUE_CENTER;
    return pan < 0 ? 0 : pan > MIDI_VALUE_MAXIMUM ? MIDI_VALUE_MAXIMUM : (uint32_t)pan;
}

void aero_note_volume(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = note_volume(rdram, ctx->r4, ctx->r5); }
void aero_note_pan(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = note_pan(rdram, ctx->r4, ctx->r5); }

static void update_note_volume(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note) {
    const int16_t volume = note_volume(rdram, note, player);
    const int32_t remaining = envelope_remaining(rdram, note, MEM_W(SEQPLAYER_CURRENT_TIME, player));
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_volume), MEM_W(SEQPLAYER_SYNTHESIZER, player),
                    ADD32(note, NOTE_VOICE), volume, remaining);
}

static void post_event(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event, int32_t delay) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_post_audio_event), ADD32(player, SEQPLAYER_EVENT_QUEUE), event, delay,
                    0);
}

static void release_voice(uint8_t* rdram, recomp_context* ctx, gpr player, gpr voice, int32_t microseconds) {
    enum { FRAME = 0x60, EVENT = 0x50 };
    const gpr note = MEM_W(VOICE_CLIENT, voice);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (MEM_BU(NOTE_ENVELOPE_PHASE, note) == PHASE_ATTACK) {
        gpr queued = MEM_W(SEQPLAYER_FIRST_EVENT, player);
        while (queued != 0) {
            const gpr next = MEM_W(LIST_NEXT, queued);
            if (MEM_H(QUEUED_TYPE, queued) == EVENT_ENVELOPE &&
                MEM_W(QUEUED_EVENT + NOTE_EVENT_VOICE, queued) == (int32_t)voice) {
                aero_queue_discard(rdram, ADD32(player, SEQPLAYER_EVENT_QUEUE), queued);
            }
            queued = next;
        }
    }
    MEM_B(NOTE_VELOCITY, note) = 0;
    MEM_B(NOTE_ENVELOPE_PHASE, note) = PHASE_RELEASE;
    MEM_B(NOTE_ENVELOPE_GAIN, note) = 0;
    MEM_W(NOTE_ENVELOPE_END_TIME, note) =
        (int32_t)((uint32_t)MEM_W(SEQPLAYER_CURRENT_TIME, player) + (uint32_t)microseconds);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_priority), MEM_W(SEQPLAYER_SYNTHESIZER, player), voice, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_volume), MEM_W(SEQPLAYER_SYNTHESIZER, player), voice, 0,
                    microseconds);
    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_H(EVENT_TYPE, event) = EVENT_NOTE_END;
    MEM_W(NOTE_EVENT_VOICE, event) = (int32_t)voice;
    post_event(rdram, ctx, player, event, microseconds);
    ctx->r29 = caller_stack;
}

void aero_release_note_voice(uint8_t* rdram, recomp_context* ctx) {
    release_voice(rdram, ctx, ctx->r4, ctx->r5, (int32_t)ctx->r6);
}

static int voice_needs_release(uint8_t* rdram, gpr player, gpr voice, int32_t microseconds) {
    int32_t elapsed = 0;
    for (gpr queued = MEM_W(SEQPLAYER_FIRST_EVENT, player); queued != 0; queued = MEM_W(LIST_NEXT, queued)) {
        elapsed = (int32_t)((uint32_t)elapsed + (uint32_t)MEM_W(QUEUED_DELTA, queued));
        if (MEM_H(QUEUED_TYPE, queued) != EVENT_NOTE_END ||
            MEM_W(QUEUED_EVENT + NOTE_EVENT_VOICE, queued) != (int32_t)voice)
            continue;
        if (elapsed <= microseconds) return 0;
        aero_queue_discard(rdram, ADD32(player, SEQPLAYER_EVENT_QUEUE), queued);
        return 1;
    }
    return 1;
}

void aero_voice_needs_release(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = voice_needs_release(rdram, ctx->r4, ctx->r5, (int32_t)ctx->r6);
}

static void free_note(uint8_t* rdram, gpr player, gpr voice) {
    const gpr target = SUB32(voice, NOTE_VOICE);
    gpr previous = 0;
    for (gpr note = MEM_W(SEQPLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
        if (note != target) {
            previous = note;
            continue;
        }
        if (previous != 0) MEM_W(NOTE_NEXT, previous) = MEM_W(NOTE_NEXT, note);
        else MEM_W(SEQPLAYER_FIRST_NOTE, player) = MEM_W(NOTE_NEXT, note);
        if (MEM_W(SEQPLAYER_LAST_NOTE, player) == (int32_t)note) MEM_W(SEQPLAYER_LAST_NOTE, player) = (int32_t)previous;
        MEM_W(NOTE_NEXT, note) = MEM_W(SEQPLAYER_FREE_NOTES, player);
        MEM_W(SEQPLAYER_FREE_NOTES, player) = (int32_t)note;
        return;
    }
}

void aero_free_note(uint8_t* rdram, recomp_context* ctx) { free_note(rdram, ctx->r4, ctx->r5); }

static gpr allocate_note(uint8_t* rdram, gpr player, uint32_t key, uint32_t velocity, uint32_t channel) {
    const gpr note = MEM_W(SEQPLAYER_FREE_NOTES, player);
    if (note == 0) return 0;
    MEM_W(SEQPLAYER_FREE_NOTES, player) = MEM_W(NOTE_NEXT, note);
    MEM_W(NOTE_NEXT, note) = 0;
    if (MEM_W(SEQPLAYER_FIRST_NOTE, player) == 0) MEM_W(SEQPLAYER_FIRST_NOTE, player) = (int32_t)note;
    else MEM_W(NOTE_NEXT, MEM_W(SEQPLAYER_LAST_NOTE, player)) = (int32_t)note;
    MEM_W(SEQPLAYER_LAST_NOTE, player) = (int32_t)note;
    MEM_B(NOTE_CHANNEL, note) = (int8_t)channel;
    MEM_B(NOTE_KEY, note) = (int8_t)key;
    MEM_B(NOTE_VELOCITY, note) = (int8_t)velocity;
    MEM_W(NOTE_VOICE + VOICE_CLIENT, note) = (int32_t)note;
    return note;
}

void aero_allocate_note(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = allocate_note(rdram, ctx->r4, (uint8_t)ctx->r5, (uint8_t)ctx->r6, (uint8_t)ctx->r7);
}

static gpr find_note(uint8_t* rdram, gpr player, uint32_t key, uint32_t channel) {
    for (gpr note = MEM_W(SEQPLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
        if (MEM_BU(NOTE_KEY, note) != key || MEM_BU(NOTE_CHANNEL, note) != channel) continue;
        const uint32_t phase = MEM_BU(NOTE_PHASE, note);
        if (phase != PHASE_RELEASE && phase != PHASE_SUSTAIN_RELEASE) return note;
    }
    return 0;
}

void aero_find_note(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = find_note(rdram, ctx->r4, (uint8_t)ctx->r5, (uint8_t)ctx->r6);
}

static gpr find_sound(uint8_t* rdram, gpr player, int32_t key, int32_t velocity, uint32_t channel) {
    enum { SOUNDS_FROM_ONE = INSTRUMENT_SOUNDS - POINTER_BYTES };
    const gpr instrument = MEM_W(CHANNEL_INSTRUMENT, channel_state(rdram, player, channel));
    int32_t first = 1;
    int32_t last = MEM_H(INSTRUMENT_SOUND_COUNT, instrument);
    while (first <= last) {
        const int32_t middle = (first + last) / 2;
        const gpr sound = MEM_W(SOUNDS_FROM_ONE + middle * POINTER_BYTES, instrument);
        const gpr map = MEM_W(SOUND_KEY_MAP, sound);
        const int below_key = key < MEM_BU(KEY_MAP_MINIMUM_KEY, map);
        const int above_key = key > MEM_BU(KEY_MAP_MAXIMUM_KEY, map);
        const int below_velocity = velocity < MEM_BU(KEY_MAP_MINIMUM_VELOCITY, map);
        const int above_velocity = velocity > MEM_BU(KEY_MAP_MAXIMUM_VELOCITY, map);
        if (!below_key && !above_key && !below_velocity && !above_velocity) return sound;
        if (below_key || (below_velocity && !above_key)) last = middle - 1;
        else first = middle + 1;
    }
    return 0;
}

void aero_find_channel_sound(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = find_sound(rdram, ctx->r4, (uint8_t)ctx->r5, (uint8_t)ctx->r6, (uint8_t)ctx->r7);
}

static void queue_sequence_event(uint8_t* rdram, recomp_context* ctx, gpr player) {
    enum { FRAME = 0x38, DELTA = 0x24, EVENT = 0x28 };
    const gpr sequence = MEM_W(SEQPLAYER_SEQUENCE, player);
    if (MEM_W(SEQPLAYER_STATE, player) != PLAYBACK_PLAYING || sequence == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr delta = ADD32(ctx->r29, DELTA);
    const gpr event = ADD32(ctx->r29, EVENT);
    if (aero_guest_result(rdram, ctx, AERO_ENTRY(aero_next_sequence_ticks), sequence, delta, 0, 0) != 0) {
        if (MEM_W(SEQPLAYER_LOOP_COUNT, player) != 0) {
            const gpr ticks = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_sequence_ticks), sequence, 0, 0, 0);
            const int32_t next = (int32_t)ADD32(ticks, POINTEE_W(delta));
            if (next >= MEM_W(MIDI_MARKER_CURRENT_TICKS, MEM_W(SEQPLAYER_LOOP_END, player))) {
                aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_sequence_marker), sequence,
                                MEM_W(SEQPLAYER_LOOP_START, player), 0, 0);
                const int32_t loops = MEM_W(SEQPLAYER_LOOP_COUNT, player);
                if (loops != LOOP_FOREVER) MEM_W(SEQPLAYER_LOOP_COUNT, player) = (int32_t)((uint32_t)loops - 1);
            }
        }
        MEM_H(EVENT_TYPE, event) = EVENT_SEQUENCE_REFERENCE;
        post_event(rdram, ctx, player, event,
                   (int32_t)((uint32_t)MEM_W(SEQPLAYER_MICROSECONDS_PER_TICK, player) * (uint32_t)POINTEE_W(delta)));
    }
    ctx->r29 = caller_stack;
}

void aero_queue_sequence_event(uint8_t* rdram, recomp_context* ctx) { queue_sequence_event(rdram, ctx, ctx->r4); }

static void set_beat_length(uint8_t* rdram, gpr player, gpr sequence, float beat_microseconds) {
    MEM_W(SEQPLAYER_MICROSECONDS_PER_TICK, player) =
        sequence != 0
            ? TRUNC_W_S(beat_microseconds * aero_guest_load_f32(rdram, sequence, MIDI_SEQUENCE_BEATS_PER_TICK))
            : SEQPLAYER_DEFAULT_MICROSECONDS_PER_TICK;
}

static void change_tempo(uint8_t* rdram, gpr event, gpr player) {
    if (MEM_BU(MIDI_EVENT_STATUS, event) != MIDI_META || MEM_BU(TEMPO_EVENT_META_TYPE, event) != MIDI_META_TEMPO)
        return;
    const int32_t tempo = (int32_t)aero_tempo_event_microseconds(rdram, event);
    set_beat_length(rdram, player, MEM_W(SEQPLAYER_SEQUENCE, player), (float)tempo);
}

void aero_change_tempo(uint8_t* rdram, recomp_context* ctx) { change_tempo(rdram, ctx->r4, ctx->r5); }

static void stop_oscillators(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x38);
    gpr queued = MEM_W(SEQPLAYER_FIRST_EVENT, player);
    while (queued != 0) {
        const int16_t type = MEM_H(QUEUED_TYPE, queued);
        const gpr next = MEM_W(LIST_NEXT, queued);
        if ((type == EVENT_TREMOLO_OSCILLATOR || type == EVENT_VIBRATO_OSCILLATOR) &&
            MEM_W(QUEUED_EVENT + OSCILLATOR_EVENT_NOTE, queued) == (int32_t)note) {
            ctx->r4 = MEM_W(QUEUED_EVENT + OSCILLATOR_EVENT_OSCILLATOR, queued);
            LOOKUP_FUNC(MEM_W(SEQPLAYER_STOP_OSCILLATOR, player))(rdram, ctx);
            aero_list_unlink(rdram, queued);
            if (next != 0) {
                MEM_W(QUEUED_DELTA, next) =
                    (int32_t)((uint32_t)MEM_W(QUEUED_DELTA, next) + (uint32_t)MEM_W(QUEUED_DELTA, queued));
            }
            aero_list_insert_after(rdram, queued, ADD32(player, SEQPLAYER_EVENT_QUEUE));
            const uint32_t finished =
                type == EVENT_TREMOLO_OSCILLATOR ? OSCILLATOR_FLAG_TREMOLO : OSCILLATOR_FLAG_VIBRATO;
            MEM_B(NOTE_OSCILLATOR_FLAGS, note) = (int8_t)(MEM_BU(NOTE_OSCILLATOR_FLAGS, note) & ~finished);
            if (MEM_BU(NOTE_OSCILLATOR_FLAGS, note) == 0) break;
        }
        queued = next;
    }
    ctx->r29 = caller_stack;
}

void aero_stop_oscillators(uint8_t* rdram, recomp_context* ctx) { stop_oscillators(rdram, ctx, ctx->r4, ctx->r5); }

static void start_oscillator(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, gpr settings,
                             int16_t event_type, uint32_t channel, uint32_t flag) {
    enum { OSCILLATOR = 0x84, VALUE = 0x8C, EVENT = 0xB4 };
    const uint32_t shape = MEM_BU(OSCILLATOR_SETTINGS_TYPE, settings);
    const gpr callback = MEM_W(SEQPLAYER_START_OSCILLATOR, player);
    if (shape == 0 || callback == 0) return;
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = MEM_BU(OSCILLATOR_SETTINGS_DEPTH, settings);
    MEM_W(STACK_ARGUMENT(5), ctx->r29) = MEM_BU(OSCILLATOR_SETTINGS_DELAY, settings);
    const int32_t delay =
        (int32_t)aero_guest_result(rdram, ctx, callback, ADD32(ctx->r29, OSCILLATOR), ADD32(ctx->r29, VALUE), shape,
                                   MEM_BU(OSCILLATOR_SETTINGS_RATE, settings));
    if (delay == 0) return;
    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_H(EVENT_TYPE, event) = event_type;
    MEM_W(OSCILLATOR_EVENT_NOTE, event) = (int32_t)note;
    MEM_W(OSCILLATOR_EVENT_OSCILLATOR, event) = MEM_W(OSCILLATOR, ctx->r29);
    if (event_type == EVENT_VIBRATO_OSCILLATOR) MEM_B(OSCILLATOR_EVENT_CHANNEL, event) = (int8_t)channel;
    post_event(rdram, ctx, player, event, delay);
    MEM_B(NOTE_OSCILLATOR_FLAGS, note) = (int8_t)(MEM_BU(NOTE_OSCILLATOR_FLAGS, note) | flag);
}

static void start_note(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel, uint32_t key,
                       uint32_t velocity) {
    enum { VALUE = 0x8C, VOICE_CONFIG = 0x9C, EVENT = 0xB4 };
    if (MEM_W(SEQPLAYER_STATE, player) != PLAYBACK_PLAYING) return;
    const gpr sound = find_sound(rdram, player, (int32_t)key, (int32_t)velocity, channel);
    if (sound == 0) return;
    const gpr config = ADD32(ctx->r29, VOICE_CONFIG);
    MEM_H(VOICE_CONFIG_PRIORITY, config) = MEM_BU(CHANNEL_PRIORITY, channel_state(rdram, player, channel));
    MEM_H(VOICE_CONFIG_EFFECT_BUS, config) = 0;
    MEM_B(VOICE_CONFIG_UNITY_PITCH, config) = 0;
    const gpr note = allocate_note(rdram, player, key, velocity, channel);
    if (note == 0) return;
    const gpr voice = ADD32(note, NOTE_VOICE);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_allocate_voice), MEM_W(SEQPLAYER_SYNTHESIZER, player), voice, config,
                    0);

    MEM_W(NOTE_SOUND, note) = (int32_t)sound;
    MEM_B(NOTE_ENVELOPE_PHASE, note) = PHASE_ATTACK;
    const int sustained = MEM_BU(CHANNEL_SUSTAIN, channel_state(rdram, player, channel)) >= MIDI_VALUE_CENTER;
    MEM_B(NOTE_PHASE, note) = sustained ? PHASE_SUSTAIN : PHASE_NOTE_ON;
    const gpr map = MEM_W(SOUND_KEY_MAP, sound);
    const int32_t cents = ((int32_t)key - MEM_BU(KEY_MAP_BASE_KEY, map)) * CENTS_PER_KEY + MEM_B(KEY_MAP_DETUNE, map);
    ctx->r4 = (int16_t)cents;
    AERO_CALL(aero_cents_to_ratio);
    aero_guest_store_f32(rdram, note, NOTE_PITCH, ctx->f0.fl);
    MEM_B(NOTE_ENVELOPE_GAIN, note) = (int8_t)MEM_BU(ENVELOPE_ATTACK_VOLUME, MEM_W(SOUND_ENVELOPE, sound));
    const uint32_t attack = (uint32_t)MEM_W(ENVELOPE_ATTACK_TIME, MEM_W(SOUND_ENVELOPE, sound));
    const uint32_t attack_end = (uint32_t)MEM_W(SEQPLAYER_CURRENT_TIME, player) + attack;
    MEM_B(NOTE_OSCILLATOR_FLAGS, note) = 0;
    MEM_W(NOTE_ENVELOPE_END_TIME, note) = (int32_t)attack_end;

    const gpr instrument = MEM_W(CHANNEL_INSTRUMENT, channel_state(rdram, player, channel));
    aero_guest_store_f32(rdram, ctx->r29, VALUE, (float)MIDI_VALUE_MAXIMUM);
    start_oscillator(rdram, ctx, player, note, ADD32(instrument, INSTRUMENT_TREMOLO), EVENT_TREMOLO_OSCILLATOR, channel,
                     OSCILLATOR_FLAG_TREMOLO);
    MEM_B(NOTE_TREMOLO, note) = (int8_t)aero_float_to_u32(aero_guest_load_f32(rdram, ctx->r29, VALUE));
    aero_guest_store_f32(rdram, ctx->r29, VALUE, 1.0f);
    start_oscillator(rdram, ctx, player, note, ADD32(instrument, INSTRUMENT_VIBRATO), EVENT_VIBRATO_OSCILLATOR, channel,
                     OSCILLATOR_FLAG_VIBRATO);
    MEM_W(NOTE_VIBRATO, note) = MEM_W(VALUE, ctx->r29);

    const gpr state = channel_state(rdram, player, channel);
    const float pitch = aero_guest_load_f32(rdram, state, CHANNEL_PITCH_BEND) *
                        aero_guest_load_f32(rdram, note, NOTE_PITCH) * aero_guest_load_f32(rdram, note, NOTE_VIBRATO);
    const uint32_t effect = MEM_BU(CHANNEL_EFFECT_MIX, state);
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = note_volume(rdram, note, player);
    MEM_W(STACK_ARGUMENT(5), ctx->r29) = (int32_t)note_pan(rdram, note, player);
    MEM_W(STACK_ARGUMENT(6), ctx->r29) = (int32_t)effect;
    MEM_W(STACK_ARGUMENT(7), ctx->r29) = MEM_W(ENVELOPE_ATTACK_TIME, MEM_W(SOUND_ENVELOPE, sound));
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_start_voice_with), MEM_W(SEQPLAYER_SYNTHESIZER, player), voice,
                    MEM_W(SOUND_WAVE_TABLE, sound), aero_float_to_word(pitch));

    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_H(EVENT_TYPE, event) = EVENT_ENVELOPE;
    MEM_W(NOTE_EVENT_VOICE, event) = (int32_t)voice;
    MEM_B(ENVELOPE_EVENT_GAIN, event) = (int8_t)MEM_BU(ENVELOPE_DECAY_VOLUME, MEM_W(SOUND_ENVELOPE, sound));
    MEM_W(ENVELOPE_EVENT_DURATION, event) = MEM_W(ENVELOPE_DECAY_TIME, MEM_W(SOUND_ENVELOPE, sound));
    post_event(rdram, ctx, player, event, MEM_W(ENVELOPE_ATTACK_TIME, MEM_W(SOUND_ENVELOPE, sound)));
}

static void release_note(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note) {
    MEM_B(NOTE_PHASE, note) = PHASE_RELEASE;
    const gpr envelope = MEM_W(SOUND_ENVELOPE, MEM_W(NOTE_SOUND, note));
    release_voice(rdram, ctx, player, ADD32(note, NOTE_VOICE), MEM_W(ENVELOPE_RELEASE_TIME, envelope));
}

static void end_note(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel, uint32_t key) {
    const gpr note = find_note(rdram, player, key, channel);
    if (note == 0) return;
    if (MEM_BU(NOTE_PHASE, note) == PHASE_SUSTAIN) MEM_B(NOTE_PHASE, note) = PHASE_SUSTAIN_RELEASE;
    else release_note(rdram, ctx, player, note);
}

static void apply_sustain(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, uint32_t value) {
    const uint32_t phase = MEM_BU(NOTE_PHASE, note);
    if (phase == PHASE_RELEASE) return;
    if (value >= MIDI_VALUE_CENTER) {
        if (phase == PHASE_NOTE_ON) MEM_B(NOTE_PHASE, note) = PHASE_SUSTAIN;
    } else if (phase == PHASE_SUSTAIN) {
        MEM_B(NOTE_PHASE, note) = PHASE_NOTE_ON;
    } else if (phase == PHASE_SUSTAIN_RELEASE) {
        release_note(rdram, ctx, player, note);
    }
}

static void apply_control(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, uint32_t control, uint32_t value) {
    const gpr voice = ADD32(note, NOTE_VOICE);
    switch (control) {
        case MIDI_CONTROL_PAN:
            aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_pan), MEM_W(SEQPLAYER_SYNTHESIZER, player), voice,
                            note_pan(rdram, note, player), 0);
            break;
        case MIDI_CONTROL_VOLUME:
            if (MEM_BU(NOTE_ENVELOPE_PHASE, note) != PHASE_RELEASE) update_note_volume(rdram, ctx, player, note);
            break;
        case MIDI_CONTROL_SUSTAIN: apply_sustain(rdram, ctx, player, note, value); break;
        case MIDI_CONTROL_EFFECT_MIX:
            aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_effect), MEM_W(SEQPLAYER_SYNTHESIZER, player), voice,
                            value, 0);
            break;
        default: break;
    }
}

static void change_control(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel, uint32_t control,
                           uint32_t value) {
    int32_t field;
    switch (control) {
        case MIDI_CONTROL_VOLUME: field = CHANNEL_VOLUME; break;
        case MIDI_CONTROL_PAN: field = CHANNEL_PAN; break;
        case MIDI_CONTROL_PRIORITY: field = CHANNEL_PRIORITY; break;
        case MIDI_CONTROL_SUSTAIN: field = CHANNEL_SUSTAIN; break;
        case MIDI_CONTROL_EFFECT_MIX: field = CHANNEL_EFFECT_MIX; break;
        default: return;
    }
    MEM_B(field, channel_state(rdram, player, channel)) = (int8_t)value;
    if (control == MIDI_CONTROL_PRIORITY) return;
    for (gpr note = MEM_W(SEQPLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
        if (MEM_BU(NOTE_CHANNEL, note) == channel) apply_control(rdram, ctx, player, note, control, value);
    }
}

static void bend_channel(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel, int32_t bend) {
    const int32_t range = MEM_H(CHANNEL_BEND_RANGE, channel_state(rdram, player, channel));
    ctx->r4 = range * bend / MIDI_BEND_CENTER;
    AERO_CALL(aero_cents_to_ratio);
    const float ratio = ctx->f0.fl;
    aero_guest_store_f32(rdram, channel_state(rdram, player, channel), CHANNEL_PITCH_BEND, ratio);
    for (gpr note = MEM_W(SEQPLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
        if (MEM_BU(NOTE_CHANNEL, note) != channel) continue;
        const float pitch = aero_guest_load_f32(rdram, note, NOTE_PITCH) * ratio *
                            aero_guest_load_f32(rdram, note, NOTE_VIBRATO);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_pitch), MEM_W(SEQPLAYER_SYNTHESIZER, player),
                        ADD32(note, NOTE_VOICE), aero_float_to_word(pitch), 0);
    }
}

static void handle_midi(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    const uint32_t status = MEM_BU(MIDI_EVENT_STATUS, event);
    const uint32_t first = MEM_BU(MIDI_EVENT_FIRST_BYTE, event);
    const uint32_t second = MEM_BU(MIDI_EVENT_SECOND_BYTE, event);
    const uint32_t channel = status & MIDI_CHANNEL_MASK;
    const gpr caller_stack = aero_guest_enter(ctx, 0xE0);
    switch (status & MIDI_STATUS_MASK) {
        case MIDI_NOTE_ON:
            if (second != 0) start_note(rdram, ctx, player, channel, first, second);
            else end_note(rdram, ctx, player, channel, first);
            break;
        case MIDI_NOTE_OFF: end_note(rdram, ctx, player, channel, first); break;
        case MIDI_KEY_PRESSURE: {
            const gpr note = find_note(rdram, player, first, channel);
            if (note == 0) break;
            MEM_B(NOTE_VELOCITY, note) = (int8_t)second;
            update_note_volume(rdram, ctx, player, note);
            break;
        }
        case MIDI_CONTROL_CHANGE: change_control(rdram, ctx, player, channel, first, second); break;
        case MIDI_PROGRAM_CHANGE: {
            const gpr bank = MEM_W(SEQPLAYER_BANK, player);
            if ((int32_t)first >= MEM_H(BANK_INSTRUMENT_COUNT, bank)) break;
            set_channel_instrument(rdram, player, MEM_W(BANK_INSTRUMENTS + first * POINTER_BYTES, bank), channel);
            break;
        }
        case MIDI_CHANNEL_PRESSURE:
            for (gpr note = MEM_W(SEQPLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
                if (MEM_BU(NOTE_CHANNEL, note) != channel) continue;
                MEM_B(NOTE_VELOCITY, note) = (int8_t)first;
                update_note_volume(rdram, ctx, player, note);
            }
            break;
        case MIDI_PITCH_BEND:
            bend_channel(rdram, ctx, player, channel,
                         (int32_t)((second << MIDI_NUMBER_BITS) + first) - MIDI_BEND_CENTER);
            break;
        default: break;
    }
    ctx->r29 = caller_stack;
}

void aero_handle_midi_event(uint8_t* rdram, recomp_context* ctx) { handle_midi(rdram, ctx, ctx->r17, ctx->r4); }

static void finish_stopping(uint8_t* rdram, recomp_context* ctx, gpr player) {
    enum { EVENT = 0xBC };
    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_W(SEQPLAYER_STATE, player) = PLAYBACK_STOPPING;
    MEM_H(EVENT_TYPE, event) = EVENT_PLAYER_STOP;
    post_event(rdram, ctx, player, event, INT32_MAX);
}

static void read_sequence(uint8_t* rdram, recomp_context* ctx, gpr player) {
    enum { EVENT = 0x88 };
    const gpr sequence = MEM_W(SEQPLAYER_SEQUENCE, player);
    if (sequence == 0) return;
    const gpr event = ADD32(ctx->r29, EVENT);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_read_midi_event), sequence, event, 0, 0);
    switch (MEM_H(EVENT_TYPE, event)) {
        case EVENT_SEQUENCE_MIDI:
            handle_midi(rdram, ctx, player, event);
            queue_sequence_event(rdram, ctx, player);
            break;
        case EVENT_TEMPO:
            change_tempo(rdram, event, player);
            queue_sequence_event(rdram, ctx, player);
            break;
        case EVENT_SEQUENCE_END: finish_stopping(rdram, ctx, player); break;
        default: break;
    }
}

static void remove_voice(uint8_t* rdram, recomp_context* ctx, gpr player, gpr voice, gpr note) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_stop_voice), MEM_W(SEQPLAYER_SYNTHESIZER, player), voice, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_free_voice), MEM_W(SEQPLAYER_SYNTHESIZER, player), voice, 0, 0);
    if (note == 0) note = MEM_W(VOICE_CLIENT, voice);
    if (MEM_BU(NOTE_OSCILLATOR_FLAGS, note) != 0) stop_oscillators(rdram, ctx, player, note);
    free_note(rdram, player, voice);
}

static void continue_envelope(uint8_t* rdram, recomp_context* ctx, gpr player) {
    const gpr voice = MEM_W(SEQPLAYER_NEXT_EVENT + NOTE_EVENT_VOICE, player);
    const gpr note = MEM_W(VOICE_CLIENT, voice);
    if (MEM_BU(NOTE_ENVELOPE_PHASE, note) == PHASE_ATTACK) MEM_B(NOTE_ENVELOPE_PHASE, note) = PHASE_DECAY;
    const int8_t gain = (int8_t)MEM_BU(SEQPLAYER_NEXT_EVENT + ENVELOPE_EVENT_GAIN, player);
    const int32_t decay = MEM_W(SEQPLAYER_NEXT_EVENT + ENVELOPE_EVENT_DURATION, player);
    MEM_B(NOTE_ENVELOPE_GAIN, note) = gain;
    MEM_W(NOTE_ENVELOPE_END_TIME, note) = (int32_t)((uint32_t)MEM_W(SEQPLAYER_CURRENT_TIME, player) + (uint32_t)decay);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_volume), MEM_W(SEQPLAYER_SYNTHESIZER, player), voice,
                    note_volume(rdram, note, player), decay);
}

static void update_oscillator(uint8_t* rdram, recomp_context* ctx, gpr player, int16_t type) {
    enum { VALUE = 0xA8, EVENT = 0xBC };
    const gpr note = MEM_W(SEQPLAYER_NEXT_EVENT + OSCILLATOR_EVENT_NOTE, player);
    const gpr oscillator = MEM_W(SEQPLAYER_NEXT_EVENT + OSCILLATOR_EVENT_OSCILLATOR, player);
    const uint32_t channel = MEM_BU(SEQPLAYER_NEXT_EVENT + OSCILLATOR_EVENT_CHANNEL, player);
    const gpr value = ADD32(ctx->r29, VALUE);
    const int32_t delay =
        (int32_t)aero_guest_result(rdram, ctx, MEM_W(SEQPLAYER_UPDATE_OSCILLATOR, player), oscillator, value, 0, 0);
    if (type == EVENT_TREMOLO_OSCILLATOR) {
        MEM_B(NOTE_TREMOLO, note) =
            (int8_t)aero_float_to_u32(aero_guest_load_f32(rdram, value, OSCILLATOR_OUTPUT_LEVEL));
        update_note_volume(rdram, ctx, player, note);
    } else {
        MEM_W(NOTE_VIBRATO, note) = MEM_W(OSCILLATOR_OUTPUT_LEVEL, value);
        const float pitch =
            aero_guest_load_f32(rdram, note, NOTE_PITCH) * aero_guest_load_f32(rdram, note, NOTE_VIBRATO);
        const float bend = aero_guest_load_f32(rdram, channel_state(rdram, player, channel), CHANNEL_PITCH_BEND);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_pitch), MEM_W(SEQPLAYER_SYNTHESIZER, player),
                        ADD32(note, NOTE_VOICE), aero_float_to_word(bend * pitch), 0);
    }
    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_H(EVENT_TYPE, event) = type;
    MEM_W(OSCILLATOR_EVENT_NOTE, event) = (int32_t)note;
    MEM_W(OSCILLATOR_EVENT_OSCILLATOR, event) = (int32_t)oscillator;
    if (type == EVENT_VIBRATO_OSCILLATOR) MEM_B(OSCILLATOR_EVENT_CHANNEL, event) = (int8_t)channel;
    post_event(rdram, ctx, player, event, delay);
}

static void stop_playing(uint8_t* rdram, recomp_context* ctx, gpr player) {
    if (MEM_W(SEQPLAYER_STATE, player) != PLAYBACK_PLAYING) return;
    const gpr events = ADD32(player, SEQPLAYER_EVENT_QUEUE);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_remove_audio_events), events, EVENT_SEQUENCE_REFERENCE, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_remove_audio_events), events, EVENT_PLAYER_MIDI, 0, 0);
    for (gpr note = MEM_W(SEQPLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
        const gpr voice = ADD32(note, NOTE_VOICE);
        if (voice_needs_release(rdram, player, voice, SEQPLAYER_STOP_FADE_MICROSECONDS)) {
            release_voice(rdram, ctx, player, voice, SEQPLAYER_STOP_FADE_MICROSECONDS);
        }
    }
    finish_stopping(rdram, ctx, player);
}

static void silence_player(uint8_t* rdram, recomp_context* ctx, gpr player) {
    if (MEM_W(SEQPLAYER_STATE, player) != PLAYBACK_STOPPING) return;
    gpr note;
    while ((note = MEM_W(SEQPLAYER_FIRST_NOTE, player)) != 0) {
        remove_voice(rdram, ctx, player, ADD32(note, NOTE_VOICE), note);
    }
    MEM_W(SEQPLAYER_CURRENT_TIME, player) = 0;
    MEM_W(SEQPLAYER_STATE, player) = PLAYBACK_STOPPED;
}

static void handle_player_event(uint8_t* rdram, recomp_context* ctx, gpr player) {
    enum { API_EVENT = 0xBC };
    const gpr event = ADD32(player, SEQPLAYER_NEXT_EVENT);
    const uint32_t type = MEM_HU(EVENT_TYPE, event);
    switch (type) {
        case EVENT_SEQUENCE_REFERENCE: read_sequence(rdram, ctx, player); break;
        case EVENT_PLAYER_MIDI: handle_midi(rdram, ctx, player, event); break;
        case EVENT_NOTE_END: remove_voice(rdram, ctx, player, MEM_W(NOTE_EVENT_VOICE, event), 0); break;
        case EVENT_ENVELOPE: continue_envelope(rdram, ctx, player); break;
        case EVENT_PLAYER_META: change_tempo(rdram, event, player); break;
        case EVENT_PLAYER_API: {
            const gpr frame = ADD32(ctx->r29, API_EVENT);
            MEM_H(EVENT_TYPE, frame) = EVENT_PLAYER_API;
            post_event(rdram, ctx, player, frame, MEM_W(SEQPLAYER_FRAME_TIME, player));
            break;
        }
        case EVENT_PLAYER_VOLUME:
            MEM_H(SEQPLAYER_VOLUME, player) = MEM_H(VOLUME_EVENT_VOLUME, event);
            for (gpr note = MEM_W(SEQPLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
                update_note_volume(rdram, ctx, player, note);
            }
            break;
        case EVENT_PLAYER_LOOP:
            MEM_W(SEQPLAYER_LOOP_START, player) = MEM_W(LOOP_EVENT_START, event);
            MEM_W(SEQPLAYER_LOOP_END, player) = MEM_W(LOOP_EVENT_END, event);
            MEM_W(SEQPLAYER_LOOP_COUNT, player) = MEM_W(LOOP_EVENT_COUNT, event);
            break;
        case EVENT_PLAYER_PRIORITY:
            MEM_B(CHANNEL_PRIORITY, channel_state(rdram, player, MEM_BU(PRIORITY_EVENT_CHANNEL, event))) =
                (int8_t)MEM_BU(PRIORITY_EVENT_PRIORITY, event);
            break;
        case EVENT_PLAYER_SEQUENCE: {
            const gpr sequence = MEM_W(SEQUENCE_EVENT_SEQUENCE, event);
            MEM_W(SEQPLAYER_SEQUENCE, player) = (int32_t)sequence;
            set_beat_length(rdram, player, sequence, DEFAULT_MICROSECONDS_PER_BEAT);
            if (MEM_W(SEQPLAYER_BANK, player) != 0) load_bank(rdram, player, MEM_W(SEQPLAYER_BANK, player));
            break;
        }
        case EVENT_PLAYER_BANK:
            MEM_W(SEQPLAYER_BANK, player) = MEM_W(BANK_EVENT_BANK, event);
            load_bank(rdram, player, MEM_W(SEQPLAYER_BANK, player));
            break;
        case EVENT_PLAYER_PLAY:
            if (MEM_W(SEQPLAYER_STATE, player) == PLAYBACK_PLAYING) break;
            MEM_W(SEQPLAYER_STATE, player) = PLAYBACK_PLAYING;
            queue_sequence_event(rdram, ctx, player);
            break;
        case EVENT_PLAYER_STOP: silence_player(rdram, ctx, player); break;
        case EVENT_PLAYER_STOPPING: stop_playing(rdram, ctx, player); break;
        case EVENT_TREMOLO_OSCILLATOR:
        case EVENT_VIBRATO_OSCILLATOR: update_oscillator(rdram, ctx, player, (int16_t)type); break;
        default: break;
    }
}

void aero_run_sequence_player(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0xD0);
    int32_t delta;
    do {
        handle_player_event(rdram, ctx, player);
        delta =
            (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_take_audio_event),
                                       ADD32(player, SEQPLAYER_EVENT_QUEUE), ADD32(player, SEQPLAYER_NEXT_EVENT), 0, 0);
        MEM_W(SEQPLAYER_NEXT_DELTA, player) = delta;
    } while (delta == 0);
    MEM_W(SEQPLAYER_CURRENT_TIME, player) =
        (int32_t)((uint32_t)MEM_W(SEQPLAYER_CURRENT_TIME, player) + (uint32_t)delta);
    ctx->r29 = caller_stack;
}

static void link_free_notes(uint8_t* rdram, gpr player, gpr config, gpr notes) {
    MEM_W(SEQPLAYER_FREE_NOTES, player) = 0;
    gpr note = notes;
    for (int32_t i = 0; i < MEM_W(SEQPLAYER_CONFIG_MAXIMUM_VOICES, config); ++i) {
        MEM_W(NOTE_NEXT, note) = MEM_W(SEQPLAYER_FREE_NOTES, player);
        MEM_W(SEQPLAYER_FREE_NOTES, player) = (int32_t)note;
        note = ADD32(note, NOTE_SIZE);
    }
    MEM_W(SEQPLAYER_FIRST_NOTE, player) = 0;
    MEM_W(SEQPLAYER_LAST_NOTE, player) = 0;
}

void aero_init_track_player(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    const gpr config = ctx->r5;
    const gpr heap = MEM_W(SEQPLAYER_CONFIG_HEAP, config);
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    MEM_W(SEQPLAYER_BANK, player) = 0;
    MEM_W(SEQPLAYER_SEQUENCE, player) = 0;
    MEM_H(SEQPLAYER_CHANNEL_MASK, player) = SEQPLAYER_DEFAULT_CHANNEL_MASK;
    MEM_W(SEQPLAYER_MICROSECONDS_PER_TICK, player) = SEQPLAYER_DEFAULT_MICROSECONDS_PER_TICK;
    MEM_W(SEQPLAYER_NEXT_DELTA, player) = 0;
    MEM_W(SEQPLAYER_STATE, player) = PLAYBACK_STOPPED;
    MEM_H(SEQPLAYER_VOLUME, player) = FULL_VOLUME;
    MEM_W(SEQPLAYER_SYNTHESIZER, player) = GLOBAL_W(SYNTHESIZER);
    MEM_W(SEQPLAYER_FRAME_TIME, player) = MICROSECONDS_PER_FRAME;
    MEM_W(SEQPLAYER_CURRENT_TIME, player) = 0;
    MEM_B(SEQPLAYER_DEBUG_FLAGS, player) = MEM_B(SEQPLAYER_CONFIG_DEBUG_FLAGS, config);
    MEM_W(SEQPLAYER_START_OSCILLATOR, player) = MEM_W(SEQPLAYER_CONFIG_START_OSCILLATOR, config);
    MEM_W(SEQPLAYER_UPDATE_OSCILLATOR, player) = MEM_W(SEQPLAYER_CONFIG_UPDATE_OSCILLATOR, config);
    MEM_W(SEQPLAYER_STOP_OSCILLATOR, player) = MEM_W(SEQPLAYER_CONFIG_STOP_OSCILLATOR, config);
    MEM_W(SEQPLAYER_LOOP_START, player) = 0;
    MEM_W(SEQPLAYER_LOOP_END, player) = 0;
    MEM_W(SEQPLAYER_LOOP_COUNT, player) = 0;
    MEM_H(SEQPLAYER_NEXT_EVENT, player) = EVENT_PLAYER_API;
    MEM_B(SEQPLAYER_MAXIMUM_CHANNELS, player) = MEM_B(SEQPLAYER_CONFIG_MAXIMUM_CHANNELS, config);
    const gpr channels = MEM_BU(SEQPLAYER_CONFIG_MAXIMUM_CHANNELS, config);
    MEM_W(SEQPLAYER_CHANNELS, player) = (int32_t)aero_audio_allocate(rdram, ctx, heap, channels, CHANNEL_SIZE);
    ctx->r4 = player;
    aero_clear_channels(rdram, ctx);
    const gpr notes = aero_audio_allocate(rdram, ctx, heap, MEM_W(SEQPLAYER_CONFIG_MAXIMUM_VOICES, config), NOTE_SIZE);
    link_free_notes(rdram, player, config, notes);
    const gpr events =
        aero_audio_allocate(rdram, ctx, heap, MEM_W(SEQPLAYER_CONFIG_MAXIMUM_EVENTS, config), QUEUED_EVENT_SIZE);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_audio_events), ADD32(player, SEQPLAYER_EVENT_QUEUE), events,
                    MEM_W(SEQPLAYER_CONFIG_MAXIMUM_EVENTS, config), 0);
    MEM_W(PLAYER_NEXT, player) = 0;
    MEM_W(PLAYER_HANDLER, player) = (int32_t)AERO_ENTRY(aero_run_sequence_player);
    MEM_W(PLAYER_CLIENT_DATA, player) = (int32_t)player;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_add_synth_player), GLOBAL_W(SYNTHESIZER), player, 0, 0);
    ctx->r29 = caller_stack;
}

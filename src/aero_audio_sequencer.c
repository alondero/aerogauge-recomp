#include "aero_audio_library.h"
#include "aero_libaudio.h"

static gpr synthesizer_of(uint8_t* rdram, gpr player) {
    return MEM_W(SEQPLAYER_SYNTHESIZER, player);
}

static gpr channel_of(uint8_t* rdram, gpr player, uint32_t channel) {
    return ADD32(MEM_W(SEQPLAYER_CHANNELS, player), channel * CHANNEL_SIZE);
}

static gpr voice_of(gpr note) {
    return ADD32(note, NOTE_VOICE);
}

static void post_event(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event, int32_t delta) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_post_audio_event), ADD32(player, SEQPLAYER_EVENT_QUEUE), event, delta,
                    0);
}

static int16_t note_volume(uint8_t* rdram, recomp_context* ctx, gpr note, gpr player) {
    return (int16_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_note_volume), note, player, 0, 0);
}

static uint8_t note_pan(uint8_t* rdram, recomp_context* ctx, gpr note, gpr player) {
    return (uint8_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_note_pan), note, player, 0, 0);
}

static void update_note_volume(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note) {
    const int16_t volume = note_volume(rdram, ctx, note, player);
    const gpr delta = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_envelope_remaining), note,
                                        MEM_W(SEQPLAYER_CURRENT_TIME, player), 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_volume), synthesizer_of(rdram, player), voice_of(note),
                    volume, delta);
}

static void set_note_voice_pitch(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, float pitch) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_pitch), synthesizer_of(rdram, player), voice_of(note),
                    aero_float_to_word(pitch), 0);
}

static void release_note(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note) {
    const gpr envelope = MEM_W(SOUND_ENVELOPE, MEM_W(NOTE_SOUND, note));
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_release_note_voice), player, voice_of(note),
                    MEM_W(ENVELOPE_RELEASE_TIME, envelope), 0);
}

static void set_beat_length(uint8_t* rdram, gpr player, float tempo) {
    const gpr sequence = MEM_W(SEQPLAYER_SEQUENCE, player);
    int32_t length = SEQPLAYER_DEFAULT_MICROSECONDS_PER_TICK;
    if (sequence != 0) {
        length =
            aero_float_to_integer(tempo * aero_guest_load_f32(rdram, sequence, COMPRESSED_SEQUENCE_BEATS_PER_TICK));
    }
    MEM_W(SEQPLAYER_MICROSECONDS_PER_TICK, player) = length;
}

void aero_set_sequence_tempo(uint8_t* rdram, recomp_context* ctx) {
    set_beat_length(rdram, ctx->r4, aero_word_to_float(ctx->r5));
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

void aero_init_sequence_player(uint8_t* rdram, recomp_context* ctx, gpr player, gpr config) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    const gpr heap = MEM_W(SEQPLAYER_CONFIG_HEAP, config);
    MEM_W(SEQPLAYER_BANK, player) = 0;
    MEM_W(SEQPLAYER_SEQUENCE, player) = 0;
    MEM_H(SEQPLAYER_CHANNEL_MASK, player) = SEQPLAYER_DEFAULT_CHANNEL_MASK;
    MEM_W(SEQPLAYER_MICROSECONDS_PER_TICK, player) = SEQPLAYER_DEFAULT_MICROSECONDS_PER_TICK;
    MEM_W(SEQPLAYER_NEXT_DELTA, player) = 0;
    MEM_W(SEQPLAYER_STATE, player) = PLAYBACK_STOPPED;
    MEM_H(SEQPLAYER_VOLUME, player) = FULL_VOLUME;
    MEM_W(SEQPLAYER_FRAME_TIME, player) = MICROSECONDS_PER_FRAME;
    MEM_W(SEQPLAYER_CURRENT_TIME, player) = 0;
    MEM_W(SEQPLAYER_SYNTHESIZER, player) = GLOBAL_W(SYNTHESIZER);
    MEM_W(SEQPLAYER_START_OSCILLATOR, player) = MEM_W(SEQPLAYER_CONFIG_START_OSCILLATOR, config);
    MEM_W(SEQPLAYER_UPDATE_OSCILLATOR, player) = MEM_W(SEQPLAYER_CONFIG_UPDATE_OSCILLATOR, config);
    MEM_W(SEQPLAYER_STOP_OSCILLATOR, player) = MEM_W(SEQPLAYER_CONFIG_STOP_OSCILLATOR, config);
    MEM_H(SEQPLAYER_NEXT_EVENT, player) = EVENT_PLAYER_API;
    MEM_B(SEQPLAYER_MAXIMUM_CHANNELS, player) = MEM_B(SEQPLAYER_CONFIG_MAXIMUM_CHANNELS, config);
    const gpr channels =
        aero_audio_allocate(rdram, ctx, heap, MEM_BU(SEQPLAYER_CONFIG_MAXIMUM_CHANNELS, config), CHANNEL_SIZE);
    MEM_W(SEQPLAYER_CHANNELS, player) = (int32_t)channels;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_clear_channels), player, 0, 0, 0);
    const gpr notes = aero_audio_allocate(rdram, ctx, heap, MEM_W(SEQPLAYER_CONFIG_MAXIMUM_VOICES, config), NOTE_SIZE);
    link_free_notes(rdram, player, config, notes);
    const gpr events =
        aero_audio_allocate(rdram, ctx, heap, MEM_W(SEQPLAYER_CONFIG_MAXIMUM_EVENTS, config), QUEUED_EVENT_SIZE);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_audio_events), ADD32(player, SEQPLAYER_EVENT_QUEUE), events,
                    MEM_W(SEQPLAYER_CONFIG_MAXIMUM_EVENTS, config), 0);
    MEM_W(PLAYER_NEXT, player) = 0;
    MEM_W(PLAYER_HANDLER, player) = (int32_t)AERO_ENTRY(aero_run_music_player);
    MEM_W(PLAYER_CLIENT_DATA, player) = (int32_t)player;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_add_synth_player), GLOBAL_W(SYNTHESIZER), player, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_create_sequence_player(uint8_t* rdram, recomp_context* ctx) {
    aero_init_sequence_player(rdram, ctx, ctx->r4, ctx->r5);
}

static void post_next_sequence_event(uint8_t* rdram, recomp_context* ctx, gpr player) {
    enum { FRAME = 0x30, DELTA = 0x1C, EVENT = 0x20 };
    const gpr sequence = MEM_W(SEQPLAYER_SEQUENCE, player);
    if (MEM_W(SEQPLAYER_STATE, player) != PLAYBACK_PLAYING || sequence == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr ticks = ADD32(ctx->r29, DELTA);
    const gpr event = ADD32(ctx->r29, EVENT);
    if ((int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_next_sequence_delta), sequence, ticks, 0, 0) != 0) {
        MEM_H(EVENT_TYPE, event) = EVENT_SEQUENCE_REFERENCE;
        const uint32_t delta = (uint32_t)MEM_W(SEQPLAYER_MICROSECONDS_PER_TICK, player) * (uint32_t)POINTEE_W(ticks);
        post_event(rdram, ctx, player, event, (int32_t)delta);
    }
    ctx->r29 = caller_stack;
}

void aero_post_next_sequence_event(uint8_t* rdram, recomp_context* ctx) {
    post_next_sequence_event(rdram, ctx, ctx->r4);
}

static void choose_initial_phase(uint8_t* rdram, gpr player, uint32_t channel, gpr note) {
    const int sustain = MEM_BU(CHANNEL_SUSTAIN, channel_of(rdram, player, channel)) >= MIDI_VALUE_CENTER;
    MEM_B(NOTE_PHASE, note) = sustain ? PHASE_SUSTAIN : PHASE_NOTE_ON;
}

static void set_note_pitch(uint8_t* rdram, recomp_context* ctx, gpr note, gpr sound, uint32_t key) {
    const gpr map = MEM_W(SOUND_KEY_MAP, sound);
    const int32_t keys = (int32_t)key - MEM_BU(KEY_MAP_BASE_KEY, map);
    const int16_t cents = (int16_t)(keys * CENTS_PER_KEY + MEM_B(KEY_MAP_DETUNE, map));
    const float ratio = aero_ratio_from_cents(rdram, ctx, cents);
    aero_guest_store_f32(rdram, note, NOTE_PITCH, ratio);
}

typedef struct { gpr player, note, state, value, event; } OscillatorStart;

static int32_t start_oscillator(uint8_t* rdram, recomp_context* ctx, const OscillatorStart* start, gpr settings) {
    const uint32_t type = MEM_BU(OSCILLATOR_SETTINGS_TYPE, settings);
    if (type == 0) return 0;
    const gpr function = MEM_W(SEQPLAYER_START_OSCILLATOR, start->player);
    if (function == 0) return 0;
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = MEM_BU(OSCILLATOR_SETTINGS_DEPTH, settings);
    const uint32_t rate = MEM_BU(OSCILLATOR_SETTINGS_RATE, settings);
    MEM_W(STACK_ARGUMENT(5), ctx->r29) = MEM_BU(OSCILLATOR_SETTINGS_DELAY, settings);
    return (int32_t)aero_guest_result(rdram, ctx, (uint32_t)function, start->state, start->value, type, rate);
}

static void start_tremolo(uint8_t* rdram, recomp_context* ctx, const OscillatorStart* start, gpr instrument) {
    aero_guest_store_f32(rdram, start->value, OSCILLATOR_OUTPUT_LEVEL, (float)MIDI_VALUE_MAXIMUM);
    const int32_t delta = start_oscillator(rdram, ctx, start, ADD32(instrument, INSTRUMENT_TREMOLO));
    if (delta != 0) {
        MEM_H(EVENT_TYPE, start->event) = EVENT_TREMOLO_OSCILLATOR;
        MEM_W(OSCILLATOR_EVENT_NOTE, start->event) = (int32_t)start->note;
        MEM_W(OSCILLATOR_EVENT_OSCILLATOR, start->event) = POINTEE_W(start->state);
        post_event(rdram, ctx, start->player, start->event, delta);
        MEM_B(NOTE_OSCILLATOR_FLAGS, start->note) =
            MEM_BU(NOTE_OSCILLATOR_FLAGS, start->note) | OSCILLATOR_FLAG_TREMOLO;
    }
    MEM_B(NOTE_TREMOLO, start->note) =
        (int8_t)aero_float_to_u32(aero_guest_load_f32(rdram, start->value, OSCILLATOR_OUTPUT_LEVEL));
}

static void start_vibrato(uint8_t* rdram, recomp_context* ctx, const OscillatorStart* start, gpr instrument,
                          uint32_t channel) {
    aero_guest_store_f32(rdram, start->value, OSCILLATOR_OUTPUT_LEVEL, 1.0f);
    const int32_t delta = start_oscillator(rdram, ctx, start, ADD32(instrument, INSTRUMENT_VIBRATO));
    if (delta != 0) {
        MEM_H(EVENT_TYPE, start->event) = EVENT_VIBRATO_OSCILLATOR;
        MEM_W(OSCILLATOR_EVENT_NOTE, start->event) = (int32_t)start->note;
        MEM_W(OSCILLATOR_EVENT_OSCILLATOR, start->event) = POINTEE_W(start->state);
        MEM_B(OSCILLATOR_EVENT_CHANNEL, start->event) = (int8_t)channel;
        post_event(rdram, ctx, start->player, start->event, delta);
        MEM_B(NOTE_OSCILLATOR_FLAGS, start->note) =
            MEM_BU(NOTE_OSCILLATOR_FLAGS, start->note) | OSCILLATOR_FLAG_VIBRATO;
    }
    aero_guest_store_f32(rdram, start->note, NOTE_VIBRATO,
                         aero_guest_load_f32(rdram, start->value, OSCILLATOR_OUTPUT_LEVEL));
}

static int32_t start_note_voice(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, gpr sound,
                                uint32_t channel) {
    const gpr settings = channel_of(rdram, player, channel);
    const float pitch = aero_guest_load_f32(rdram, settings, CHANNEL_PITCH_BEND) *
                        aero_guest_load_f32(rdram, note, NOTE_PITCH) *
                        aero_guest_load_f32(rdram, note, NOTE_VIBRATO);
    const uint8_t effect_mix = MEM_BU(CHANNEL_EFFECT_MIX, settings);
    const uint8_t pan = note_pan(rdram, ctx, note, player);
    const int16_t volume = note_volume(rdram, ctx, note, player);
    const int32_t attack_time = MEM_W(ENVELOPE_ATTACK_TIME, MEM_W(SOUND_ENVELOPE, sound));
    const uint32_t output = MEM_BU(SOUND_OUTPUT_MODE, SOUND_SETTINGS);
    if (output == OUTPUT_STEREO || output == OUTPUT_MONO) {
        MEM_W(STACK_ARGUMENT(4), ctx->r29) = volume;
        MEM_W(STACK_ARGUMENT(5), ctx->r29) = output == OUTPUT_STEREO ? pan : PAN_CENTER;
        MEM_W(STACK_ARGUMENT(6), ctx->r29) = effect_mix;
        MEM_W(STACK_ARGUMENT(7), ctx->r29) = attack_time;
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_start_voice_with), synthesizer_of(rdram, player),
                        voice_of(note), MEM_W(SOUND_WAVE_TABLE, sound), aero_float_to_word(pitch));
    }
    return attack_time;
}

static void schedule_decay(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, gpr sound, gpr event,
                           int32_t attack_time) {
    MEM_H(EVENT_TYPE, event) = EVENT_ENVELOPE;
    MEM_W(NOTE_EVENT_VOICE, event) = (int32_t)voice_of(note);
    MEM_B(ENVELOPE_EVENT_GAIN, event) = MEM_B(ENVELOPE_DECAY_VOLUME, MEM_W(SOUND_ENVELOPE, sound));
    MEM_W(ENVELOPE_EVENT_DURATION, event) = MEM_W(ENVELOPE_DECAY_TIME, MEM_W(SOUND_ENVELOPE, sound));
    post_event(rdram, ctx, player, event, attack_time);
}

static void schedule_note_off(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note_event, gpr event, uint32_t key,
                              uint32_t channel) {
    if (MEM_W(MIDI_EVENT_DURATION, note_event) == 0) return;
    MEM_H(EVENT_TYPE, event) = EVENT_COMPRESSED_NOTE_OFF;
    MEM_B(MIDI_EVENT_STATUS, event) = (int8_t)(channel | MIDI_NOTE_OFF);
    MEM_B(MIDI_EVENT_SECOND_BYTE, event) = 0;
    MEM_B(MIDI_EVENT_FIRST_BYTE, event) = (int8_t)key;
    const uint32_t delta =
        (uint32_t)MEM_W(SEQPLAYER_MICROSECONDS_PER_TICK, player) * (uint32_t)MEM_W(MIDI_EVENT_DURATION, note_event);
    post_event(rdram, ctx, player, event, (int32_t)delta);
}

static void play_note(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note_event, gpr note, gpr sound,
                      uint32_t key, uint32_t channel) {
    enum { STATE = 0x6C, VALUE = 0x74, EVENT = 0x9C };
    const OscillatorStart start = {
        player, note, ADD32(ctx->r29, STATE), ADD32(ctx->r29, VALUE), ADD32(ctx->r29, EVENT),
    };
    MEM_B(NOTE_ENVELOPE_PHASE, note) = PHASE_ATTACK;
    MEM_W(NOTE_SOUND, note) = (int32_t)sound;
    choose_initial_phase(rdram, player, channel, note);
    set_note_pitch(rdram, ctx, note, sound, key);
    MEM_B(NOTE_ENVELOPE_GAIN, note) = MEM_B(ENVELOPE_ATTACK_VOLUME, MEM_W(SOUND_ENVELOPE, sound));
    const uint32_t attack_time = (uint32_t)MEM_W(ENVELOPE_ATTACK_TIME, MEM_W(SOUND_ENVELOPE, sound));
    MEM_B(NOTE_OSCILLATOR_FLAGS, note) = 0;
    MEM_W(NOTE_ENVELOPE_END_TIME, note) = (int32_t)((uint32_t)MEM_W(SEQPLAYER_CURRENT_TIME, player) + attack_time);
    const gpr instrument = MEM_W(CHANNEL_INSTRUMENT, channel_of(rdram, player, channel));
    start_tremolo(rdram, ctx, &start, instrument);
    start_vibrato(rdram, ctx, &start, instrument, channel);
    const int32_t decay_start = start_note_voice(rdram, ctx, player, note, sound, channel);
    schedule_decay(rdram, ctx, player, note, sound, start.event, decay_start);
    schedule_note_off(rdram, ctx, player, note_event, start.event, key, channel);
}

enum { MIDI_FRAME = 0xC8, STACKED_KEY = 0xBA, STACKED_CHANNEL = 0xBB };

static void note_on(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note_event, uint32_t key, uint32_t velocity,
                    uint32_t channel) {
    enum { VOICE_CONFIG = 0x84 };
    if (MEM_W(SEQPLAYER_STATE, player) != PLAYBACK_PLAYING) return;
    MEM_B(STACKED_CHANNEL, ctx->r29) = (int8_t)channel;
    const gpr sound =
        aero_guest_result(rdram, ctx, AERO_ENTRY(aero_find_channel_sound), player, key, velocity, channel);
    if (sound == 0) return;
    const gpr voice_config = ADD32(ctx->r29, VOICE_CONFIG);
    MEM_H(VOICE_CONFIG_PRIORITY, voice_config) = MEM_BU(CHANNEL_PRIORITY, channel_of(rdram, player, channel));
    MEM_H(VOICE_CONFIG_EFFECT_BUS, voice_config) = 0;
    MEM_B(VOICE_CONFIG_UNITY_PITCH, voice_config) = 0;
    const gpr note = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_allocate_note), player, key, velocity, channel);
    if (note == 0) return;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_allocate_voice), synthesizer_of(rdram, player), voice_of(note),
                    voice_config, 0);
    play_note(rdram, ctx, player, note_event, note, sound, key, channel);
}

static gpr find_note(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t key, uint32_t channel) {
    return aero_guest_result(rdram, ctx, AERO_ENTRY(aero_find_note), player, key, channel, 0);
}

static void note_off(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t key, uint32_t channel) {
    const gpr note = find_note(rdram, ctx, player, key, channel);
    if (note == 0) return;
    if (MEM_BU(NOTE_PHASE, note) == PHASE_SUSTAIN) {
        MEM_B(NOTE_PHASE, note) = PHASE_SUSTAIN_RELEASE;
        return;
    }
    MEM_B(NOTE_PHASE, note) = PHASE_RELEASE;
    release_note(rdram, ctx, player, note);
}

static void set_velocity(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, uint32_t velocity) {
    MEM_B(NOTE_VELOCITY, note) = (int8_t)velocity;
    update_note_volume(rdram, ctx, player, note);
}

static void change_sustain(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, uint32_t sustain) {
    const uint32_t phase = MEM_BU(NOTE_PHASE, note);
    if (phase == PHASE_RELEASE) return;
    if (sustain >= MIDI_VALUE_CENTER) {
        if (phase == PHASE_NOTE_ON) MEM_B(NOTE_PHASE, note) = PHASE_SUSTAIN;
    } else if (phase == PHASE_SUSTAIN) {
        MEM_B(NOTE_PHASE, note) = PHASE_NOTE_ON;
    } else if (phase == PHASE_SUSTAIN_RELEASE) {
        MEM_B(NOTE_PHASE, note) = PHASE_RELEASE;
        release_note(rdram, ctx, player, note);
    }
}

static void write_voice_pan(uint8_t* rdram, recomp_context* ctx, gpr synthesizer, gpr voice, uint32_t pan) {
    if (MEM_W(VOICE_PHYSICAL_VOICE, voice) == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr parameter = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_allocate_synth_update), 0, 0, 0, 0);
    if (parameter != 0) {
        const uint32_t offset = (uint32_t)MEM_W(PVOICE_OFFSET, MEM_W(VOICE_PHYSICAL_VOICE, voice));
        const uint32_t time = (uint32_t)MEM_W(SYNTH_PARAMETER_SAMPLES, synthesizer);
        MEM_H(PARAMETER_TYPE, parameter) = FILTER_SET_PAN;
        MEM_W(PARAMETER_TIME, parameter) = (int32_t)(time + offset);
        const uint32_t output = MEM_BU(SOUND_OUTPUT_MODE, SOUND_SETTINGS);
        if (output == OUTPUT_STEREO) {
            MEM_W(PARAMETER_DATA, parameter) = (int32_t)pan;
        } else if (output == OUTPUT_MONO) {
            MEM_W(PARAMETER_DATA, parameter) = PAN_CENTER;
        }
        MEM_W(PARAMETER_NEXT, parameter) = 0;
        const gpr filter = MEM_W(PVOICE_CHANNEL_KNOB, MEM_W(VOICE_PHYSICAL_VOICE, voice));
        aero_guest_call(rdram, ctx, (uint32_t)MEM_W(FILTER_SET_PARAMETER, filter), filter, FILTER_ADD_UPDATE,
                        parameter, 0);
    }
    ctx->r29 = caller_stack;
}

void aero_set_voice_pan(uint8_t* rdram, recomp_context* ctx) {
    write_voice_pan(rdram, ctx, ctx->r4, ctx->r5, (uint8_t)ctx->r6);
}

static void refresh_note_pan(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note) {
    const uint8_t pan = note_pan(rdram, ctx, note, player);
    const uint32_t output = MEM_BU(SOUND_OUTPUT_MODE, SOUND_SETTINGS);
    if (output == OUTPUT_STEREO) {
        write_voice_pan(rdram, ctx, synthesizer_of(rdram, player), voice_of(note), pan);
    } else if (output == OUTPUT_MONO) {
        write_voice_pan(rdram, ctx, synthesizer_of(rdram, player), voice_of(note), PAN_CENTER);
    }
}

static void store_control(uint8_t* rdram, gpr player, uint32_t channel, uint32_t control, uint32_t value) {
    switch (control) {
        case MIDI_CONTROL_VOLUME:
            MEM_B(CHANNEL_VOLUME, channel_of(rdram, player, channel)) = (int8_t)value;
            break;
        case MIDI_CONTROL_PAN:
            if (MEM_BU(SOUND_OUTPUT_MODE, SOUND_SETTINGS) == OUTPUT_STEREO || value != PAN_CENTER) {
                MEM_B(CHANNEL_PAN, channel_of(rdram, player, channel)) = (int8_t)value;
            }
            break;
        case MIDI_CONTROL_PRIORITY:
            MEM_B(CHANNEL_PRIORITY, channel_of(rdram, player, channel)) = (int8_t)value;
            break;
        case MIDI_CONTROL_SUSTAIN:
            MEM_B(CHANNEL_SUSTAIN, channel_of(rdram, player, channel)) = (int8_t)value;
            break;
        case MIDI_CONTROL_EFFECT_MIX:
            MEM_B(CHANNEL_EFFECT_MIX, channel_of(rdram, player, channel)) = (int8_t)value;
            break;
        default:
            break;
    }
}

static void apply_control(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, uint32_t control,
                          uint32_t value) {
    switch (control) {
        case MIDI_CONTROL_VOLUME:
            if (MEM_BU(NOTE_ENVELOPE_PHASE, note) != PHASE_RELEASE) update_note_volume(rdram, ctx, player, note);
            break;
        case MIDI_CONTROL_PAN:
            refresh_note_pan(rdram, ctx, player, note);
            break;
        case MIDI_CONTROL_SUSTAIN:
            change_sustain(rdram, ctx, player, note, value);
            break;
        case MIDI_CONTROL_EFFECT_MIX:
            aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_effect), synthesizer_of(rdram, player),
                            voice_of(note), value, 0);
            break;
        default:
            break;
    }
}

static int control_affects_notes(uint32_t control) {
    return control == MIDI_CONTROL_VOLUME || control == MIDI_CONTROL_PAN || control == MIDI_CONTROL_SUSTAIN ||
           control == MIDI_CONTROL_EFFECT_MIX;
}

static void change_control(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel, uint32_t control,
                           uint32_t value) {
    store_control(rdram, player, channel, control, value);
    if (!control_affects_notes(control)) return;
    for (gpr note = MEM_W(SEQPLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
        if (MEM_BU(NOTE_CHANNEL, note) == channel) apply_control(rdram, ctx, player, note, control, value);
    }
}

static void change_program(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel, uint32_t program) {
    const gpr bank = MEM_W(SEQPLAYER_BANK, player);
    if ((int32_t)program >= MEM_H(BANK_INSTRUMENT_COUNT, bank)) return;
    const gpr instrument = MEM_W(BANK_INSTRUMENTS + program * POINTER_BYTES, bank);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_channel_instrument), player, instrument, channel, 0);
}

static void change_channel_pressure(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel,
                                    uint32_t velocity) {
    for (gpr note = MEM_W(SEQPLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
        if (MEM_BU(NOTE_CHANNEL, note) == channel) set_velocity(rdram, ctx, player, note, velocity);
    }
}

static void bend_pitch(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel, uint32_t low,
                       uint32_t high) {
    const int32_t range = MEM_H(CHANNEL_BEND_RANGE, channel_of(rdram, player, channel));
    const int32_t cents =
        range * ((int32_t)(high << MIDI_NUMBER_BITS) + (int32_t)low - MIDI_BEND_CENTER) / MIDI_BEND_CENTER;
    MEM_B(STACKED_CHANNEL, ctx->r29) = (int8_t)channel;
    const float bend = aero_ratio_from_cents(rdram, ctx, cents);
    aero_guest_store_f32(rdram, channel_of(rdram, player, channel), CHANNEL_PITCH_BEND, bend);
    for (gpr note = MEM_W(SEQPLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
        if (MEM_BU(NOTE_CHANNEL, note) != channel) continue;
        const float pitch = aero_guest_load_f32(rdram, note, NOTE_PITCH) * bend *
                            aero_guest_load_f32(rdram, note, NOTE_VIBRATO);
        set_note_voice_pitch(rdram, ctx, player, note, pitch);
    }
}

static void handle_midi(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    const gpr caller_stack = aero_guest_enter(ctx, MIDI_FRAME);
    const uint32_t status = MEM_BU(MIDI_EVENT_STATUS, event);
    const uint32_t channel = status & MIDI_CHANNEL_MASK;
    const uint32_t first = MEM_BU(MIDI_EVENT_FIRST_BYTE, event);
    const uint32_t second = MEM_BU(MIDI_EVENT_SECOND_BYTE, event);
    MEM_B(STACKED_KEY, ctx->r29) = (int8_t)first;
    switch (status & MIDI_STATUS_MASK) {
        case MIDI_NOTE_ON:
            if (second != 0) {
                note_on(rdram, ctx, player, event, first, second, channel);
            } else {
                note_off(rdram, ctx, player, first, channel);
            }
            break;
        case MIDI_NOTE_OFF:
            note_off(rdram, ctx, player, first, channel);
            break;
        case MIDI_KEY_PRESSURE: {
            const gpr note = find_note(rdram, ctx, player, first, channel);
            if (note != 0) set_velocity(rdram, ctx, player, note, second);
            break;
        }
        case MIDI_CONTROL_CHANGE:
            change_control(rdram, ctx, player, channel, first, second);
            break;
        case MIDI_PROGRAM_CHANGE:
            change_program(rdram, ctx, player, channel, first);
            break;
        case MIDI_CHANNEL_PRESSURE:
            change_channel_pressure(rdram, ctx, player, channel, first);
            break;
        case MIDI_PITCH_BEND:
            bend_pitch(rdram, ctx, player, channel, first, second);
            break;
        default:
            break;
    }
    ctx->r29 = caller_stack;
}

void aero_handle_sequence_midi(uint8_t* rdram, recomp_context* ctx) {
    handle_midi(rdram, ctx, ctx->r4, ctx->r5);
}

static void requeue_event(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr item) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const gpr mask = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), OS_IM_NONE, 0, 0, 0);
    for (gpr node = ADD32(queue, EVENT_QUEUE_PENDING_EVENTS); node != 0; node = MEM_W(LIST_NEXT, node)) {
        const gpr next = MEM_W(LIST_NEXT, node);
        if (next == 0) {
            aero_guest_call(rdram, ctx, AERO_ENTRY(aero_insert_audio_node), item, node, 0, 0);
            break;
        }
        const int32_t delta = MEM_W(QUEUED_DELTA, item);
        const int32_t next_delta = MEM_W(QUEUED_DELTA, next);
        if (delta < next_delta) {
            MEM_W(QUEUED_DELTA, next) = (int32_t)((uint32_t)next_delta - (uint32_t)delta);
            aero_guest_call(rdram, ctx, AERO_ENTRY(aero_insert_audio_node), item, node, 0, 0);
            break;
        }
        MEM_W(QUEUED_DELTA, item) = (int32_t)((uint32_t)delta - (uint32_t)next_delta);
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), mask, 0, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_requeue_sequence_event(uint8_t* rdram, recomp_context* ctx) {
    requeue_event(rdram, ctx, ctx->r4, ctx->r5);
}

static gpr take_pending_note_offs(uint8_t* rdram, recomp_context* ctx, gpr player) {
    gpr taken = 0;
    uint32_t time = 0;
    gpr next;
    for (gpr item = MEM_W(SEQPLAYER_FIRST_EVENT, player); item != 0; item = next) {
        const int32_t type = MEM_H(QUEUED_TYPE, item);
        time += (uint32_t)MEM_W(QUEUED_DELTA, item);
        next = MEM_W(LIST_NEXT, item);
        if (type != EVENT_COMPRESSED_NOTE_OFF) continue;
        const uint32_t due = time;
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_unlink_audio_node), item, 0, 0, 0);
        if (taken != 0) {
            aero_guest_call(rdram, ctx, AERO_ENTRY(aero_insert_audio_node), item, taken, 0, 0);
        } else {
            MEM_W(LIST_NEXT, item) = 0;
            MEM_W(LIST_PREVIOUS, item) = 0;
            taken = item;
        }
        if (next != 0) {
            const uint32_t delta = (uint32_t)MEM_W(QUEUED_DELTA, item);
            time -= delta;
            MEM_W(QUEUED_DELTA, next) = (int32_t)((uint32_t)MEM_W(QUEUED_DELTA, next) + delta);
        }
        MEM_W(QUEUED_DELTA, item) = (int32_t)due;
    }
    return taken;
}

static void change_tempo(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    if (MEM_BU(MIDI_EVENT_STATUS, event) != MIDI_META) return;
    if (MEM_BU(TEMPO_EVENT_META_TYPE, event) != MIDI_META_TEMPO) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x38);
    const int32_t tempo = (int32_t)aero_tempo_event_microseconds(rdram, event);
    const int32_t old_length = MEM_W(SEQPLAYER_MICROSECONDS_PER_TICK, player);
    set_beat_length(rdram, player, (float)tempo);
    gpr next;
    for (gpr item = take_pending_note_offs(rdram, ctx, player); item != 0; item = next) {
        const uint32_t new_length = (uint32_t)MEM_W(SEQPLAYER_MICROSECONDS_PER_TICK, player);
        next = MEM_W(LIST_NEXT, item);
        const uint32_t ticks = (uint32_t)(MEM_W(QUEUED_DELTA, item) / old_length);
        MEM_W(QUEUED_DELTA, item) = (int32_t)(new_length * ticks);
        requeue_event(rdram, ctx, ADD32(player, SEQPLAYER_EVENT_QUEUE), item);
    }
    ctx->r29 = caller_stack;
}

void aero_change_sequence_tempo(uint8_t* rdram, recomp_context* ctx) {
    change_tempo(rdram, ctx, ctx->r4, ctx->r5);
}

static void begin_stopping(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    MEM_W(SEQPLAYER_STATE, player) = PLAYBACK_STOPPING;
    MEM_H(EVENT_TYPE, event) = EVENT_PLAYER_STOP;
    post_event(rdram, ctx, player, event, INT32_MAX);
}

static void read_sequence_event(uint8_t* rdram, recomp_context* ctx, gpr player) {
    enum { FRAME = 0x38, EVENT = 0x28 };
    const gpr sequence = MEM_W(SEQPLAYER_SEQUENCE, player);
    if (sequence == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr event = ADD32(ctx->r29, EVENT);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_read_sequence_event), sequence, event, 0, 0);
    switch (MEM_H(EVENT_TYPE, event)) {
        case EVENT_SEQUENCE_MIDI:
            handle_midi(rdram, ctx, player, event);
            post_next_sequence_event(rdram, ctx, player);
            break;
        case EVENT_TEMPO:
            change_tempo(rdram, ctx, player, event);
            post_next_sequence_event(rdram, ctx, player);
            break;
        case EVENT_SEQUENCE_END:
            begin_stopping(rdram, ctx, player, event);
            break;
        case EVENT_TRACK_END:
        case EVENT_COMPRESSED_LOOP_START:
        case EVENT_COMPRESSED_LOOP_END:
            post_next_sequence_event(rdram, ctx, player);
            break;
        default:
            break;
    }
    ctx->r29 = caller_stack;
}

void aero_read_music_event(uint8_t* rdram, recomp_context* ctx) {
    read_sequence_event(rdram, ctx, ctx->r4);
}

static void free_note(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, gpr voice) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_stop_voice), synthesizer_of(rdram, player), voice, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_free_voice), synthesizer_of(rdram, player), voice, 0, 0);
    if (note == 0) note = MEM_W(VOICE_CLIENT, voice);
    if (MEM_BU(NOTE_OSCILLATOR_FLAGS, note) != 0) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_stop_oscillators), player, note, 0, 0);
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_free_note), player, voice, 0, 0);
}

static void advance_envelope(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    const gpr voice = MEM_W(NOTE_EVENT_VOICE, event);
    const gpr note = MEM_W(VOICE_CLIENT, voice);
    if (MEM_BU(NOTE_ENVELOPE_PHASE, note) == PHASE_ATTACK) MEM_B(NOTE_ENVELOPE_PHASE, note) = PHASE_DECAY;
    const int32_t delta = MEM_W(ENVELOPE_EVENT_DURATION, event);
    MEM_W(NOTE_ENVELOPE_END_TIME, note) = (int32_t)((uint32_t)MEM_W(SEQPLAYER_CURRENT_TIME, player) + (uint32_t)delta);
    MEM_B(NOTE_ENVELOPE_GAIN, note) = MEM_B(ENVELOPE_EVENT_GAIN, event);
    const int16_t volume = note_volume(rdram, ctx, note, player);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_voice_volume), synthesizer_of(rdram, player), voice, volume, delta);
}

typedef struct { gpr value, event; } HandlerStack;

static int32_t step_oscillator(uint8_t* rdram, recomp_context* ctx, gpr player, gpr oscillator, gpr value) {
    const uint32_t function = (uint32_t)MEM_W(SEQPLAYER_UPDATE_OSCILLATOR, player);
    return (int32_t)aero_guest_result(rdram, ctx, function, oscillator, value, 0, 0);
}

static void advance_tremolo(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event, HandlerStack stack) {
    const gpr oscillator = MEM_W(OSCILLATOR_EVENT_OSCILLATOR, event);
    const gpr note = MEM_W(OSCILLATOR_EVENT_NOTE, event);
    const int32_t delta = step_oscillator(rdram, ctx, player, oscillator, stack.value);
    MEM_B(NOTE_TREMOLO, note) =
        (int8_t)aero_float_to_u32(aero_guest_load_f32(rdram, stack.value, OSCILLATOR_OUTPUT_LEVEL));
    update_note_volume(rdram, ctx, player, note);
    MEM_H(EVENT_TYPE, stack.event) = EVENT_TREMOLO_OSCILLATOR;
    MEM_W(OSCILLATOR_EVENT_NOTE, stack.event) = (int32_t)note;
    MEM_W(OSCILLATOR_EVENT_OSCILLATOR, stack.event) = (int32_t)oscillator;
    post_event(rdram, ctx, player, stack.event, delta);
}

static void advance_vibrato(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event, HandlerStack stack) {
    const gpr oscillator = MEM_W(OSCILLATOR_EVENT_OSCILLATOR, event);
    const gpr note = MEM_W(OSCILLATOR_EVENT_NOTE, event);
    const uint32_t channel = MEM_BU(OSCILLATOR_EVENT_CHANNEL, event);
    const int32_t delta = step_oscillator(rdram, ctx, player, oscillator, stack.value);
    const float vibrato = aero_guest_load_f32(rdram, stack.value, OSCILLATOR_OUTPUT_LEVEL);
    const float pitch = aero_guest_load_f32(rdram, note, NOTE_PITCH);
    aero_guest_store_f32(rdram, note, NOTE_VIBRATO, vibrato);
    const float bend = aero_guest_load_f32(rdram, channel_of(rdram, player, channel), CHANNEL_PITCH_BEND);
    set_note_voice_pitch(rdram, ctx, player, note, bend * (pitch * vibrato));
    MEM_H(EVENT_TYPE, stack.event) = EVENT_VIBRATO_OSCILLATOR;
    MEM_W(OSCILLATOR_EVENT_NOTE, stack.event) = (int32_t)note;
    MEM_W(OSCILLATOR_EVENT_OSCILLATOR, stack.event) = (int32_t)oscillator;
    MEM_B(OSCILLATOR_EVENT_CHANNEL, stack.event) = (int8_t)channel;
    post_event(rdram, ctx, player, stack.event, delta);
}

static void change_player_volume(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    MEM_H(SEQPLAYER_VOLUME, player) = MEM_H(VOLUME_EVENT_VOLUME, event);
    for (gpr note = MEM_W(SEQPLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
        update_note_volume(rdram, ctx, player, note);
    }
}

static void finish_stopping(uint8_t* rdram, recomp_context* ctx, gpr player) {
    if (MEM_W(SEQPLAYER_STATE, player) != PLAYBACK_STOPPING) return;
    for (gpr note = MEM_W(SEQPLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(SEQPLAYER_FIRST_NOTE, player)) {
        free_note(rdram, ctx, player, note, voice_of(note));
    }
    MEM_W(SEQPLAYER_STATE, player) = PLAYBACK_STOPPED;
}

static void stop_playing(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    static const uint8_t discarded[] = {EVENT_SEQUENCE_REFERENCE, EVENT_COMPRESSED_NOTE_OFF, EVENT_PLAYER_MIDI};
    if (MEM_W(SEQPLAYER_STATE, player) != PLAYBACK_PLAYING) return;
    for (unsigned i = 0; i < sizeof(discarded); ++i) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_remove_audio_events), ADD32(player, SEQPLAYER_EVENT_QUEUE),
                        discarded[i], 0, 0);
    }
    for (gpr note = MEM_W(SEQPLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
        const gpr voice = voice_of(note);
        const gpr kill = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_voice_needs_release), player, voice,
                                           SEQPLAYER_STOP_FADE_MICROSECONDS, 0);
        if ((int32_t)kill != 0) {
            aero_guest_call(rdram, ctx, AERO_ENTRY(aero_release_note_voice), player, voice,
                            SEQPLAYER_STOP_FADE_MICROSECONDS, 0);
        }
    }
    begin_stopping(rdram, ctx, player, event);
}

static void change_sequence(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    MEM_W(SEQPLAYER_SEQUENCE, player) = MEM_W(SEQUENCE_EVENT_SEQUENCE, event);
    set_beat_length(rdram, player, DEFAULT_MICROSECONDS_PER_BEAT);
    const gpr bank = MEM_W(SEQPLAYER_BANK, player);
    if (bank != 0) aero_guest_call(rdram, ctx, AERO_ENTRY(aero_load_player_bank), player, bank, 0, 0);
}

static void handle_player_event(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event, HandlerStack stack) {
    switch (MEM_HU(EVENT_TYPE, event)) {
        case EVENT_SEQUENCE_REFERENCE:
            read_sequence_event(rdram, ctx, player);
            break;
        case EVENT_PLAYER_API:
            MEM_H(EVENT_TYPE, stack.event) = EVENT_PLAYER_API;
            post_event(rdram, ctx, player, stack.event, MEM_W(SEQPLAYER_FRAME_TIME, player));
            break;
        case EVENT_NOTE_END:
            free_note(rdram, ctx, player, 0, MEM_W(NOTE_EVENT_VOICE, event));
            break;
        case EVENT_ENVELOPE:
            advance_envelope(rdram, ctx, player, event);
            break;
        case EVENT_TREMOLO_OSCILLATOR:
            advance_tremolo(rdram, ctx, player, event, stack);
            break;
        case EVENT_VIBRATO_OSCILLATOR:
            advance_vibrato(rdram, ctx, player, event, stack);
            break;
        case EVENT_PLAYER_MIDI:
        case EVENT_COMPRESSED_NOTE_OFF:
            handle_midi(rdram, ctx, player, event);
            break;
        case EVENT_PLAYER_META:
            change_tempo(rdram, ctx, player, event);
            break;
        case EVENT_PLAYER_VOLUME:
            change_player_volume(rdram, ctx, player, event);
            break;
        case EVENT_PLAYER_PLAY:
            if (MEM_W(SEQPLAYER_STATE, player) != PLAYBACK_PLAYING) {
                MEM_W(SEQPLAYER_STATE, player) = PLAYBACK_PLAYING;
                post_next_sequence_event(rdram, ctx, player);
            }
            break;
        case EVENT_PLAYER_STOP:
            finish_stopping(rdram, ctx, player);
            break;
        case EVENT_PLAYER_STOPPING:
            stop_playing(rdram, ctx, player, stack.event);
            break;
        case EVENT_PLAYER_PRIORITY: {
            const gpr channel = channel_of(rdram, player, MEM_BU(PRIORITY_EVENT_CHANNEL, event));
            MEM_B(CHANNEL_PRIORITY, channel) = MEM_B(PRIORITY_EVENT_PRIORITY, event);
            break;
        }
        case EVENT_PLAYER_SEQUENCE:
            change_sequence(rdram, ctx, player, event);
            break;
        case EVENT_PLAYER_BANK: {
            const gpr bank = MEM_W(BANK_EVENT_BANK, event);
            MEM_W(SEQPLAYER_BANK, player) = (int32_t)bank;
            aero_guest_call(rdram, ctx, AERO_ENTRY(aero_load_player_bank), player, bank, 0, 0);
            break;
        }
        default:
            break;
    }
}

void aero_run_music_player(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x80, VALUE = 0x58, EVENT = 0x6C };
    const gpr player = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr event = ADD32(player, SEQPLAYER_NEXT_EVENT);
    const HandlerStack stack = {ADD32(ctx->r29, VALUE), ADD32(ctx->r29, EVENT)};
    int32_t delta;
    do {
        handle_player_event(rdram, ctx, player, event, stack);
        delta = (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_take_audio_event),
                                           ADD32(player, SEQPLAYER_EVENT_QUEUE), event, 0, 0);
        MEM_W(SEQPLAYER_NEXT_DELTA, player) = delta;
    } while (delta == 0);
    MEM_W(SEQPLAYER_CURRENT_TIME, player) =
        (int32_t)((uint32_t)MEM_W(SEQPLAYER_CURRENT_TIME, player) + (uint32_t)delta);
    ctx->r2 = delta;
    ctx->r29 = caller_stack;
}

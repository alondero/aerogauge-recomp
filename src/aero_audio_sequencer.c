#include "aero_audio_library.h"

#define SYNTHESIZER               AERO_GUEST(0x80092E40u, 0x80090D90u)

#define SEQUENCER_INIT_BANK       AERO_ADDR(0x800688F4u, 0x80069384u)
#define SEQUENCER_SET_INSTRUMENT  AERO_ADDR(0x80068820u, 0x800692B0u)
#define SEQUENCER_RELEASE_VOICE   AERO_ADDR(0x80068A5Cu, 0x800694ECu)
#define SEQUENCER_NEEDS_NOTE_KILL AERO_ADDR(0x80068B88u, 0x80069618u)
#define SEQUENCER_UNMAP_VOICE     AERO_ADDR(0x80068C30u, 0x800696C0u)
#define SEQUENCER_VOICE_PAN       AERO_ADDR(0x80068DF4u, 0x80069884u)
#define SEQUENCER_VOICE_DELTA     AERO_ADDR(0x800689B0u, 0x80069440u)
#define SEQUENCER_VOICE_VOLUME    AERO_ADDR(0x800689D4u, 0x80069464u)
#define SEQUENCER_LOOKUP_VOICE    AERO_ADDR(0x80068E3Cu, 0x800698CCu)
#define SEQUENCER_MAP_VOICE       AERO_ADDR(0x80068EB0u, 0x80069940u)
#define SEQUENCER_LOOKUP_SOUND    AERO_ADDR(0x80068F20u, 0x800699B0u)
#define SEQUENCER_STOP_OSCILLATOR AERO_ADDR(0x80069E60u, 0x8006A8F0u)
#define SEQUENCER_INIT_CHANNELS   AERO_ADDR(0x80069F64u, 0x8006A9F4u)
#define QUEUE_FLUSH_TYPE          AERO_ADDR(0x8006A160u, 0x8006ABF0u)
#define QUEUE_POST_EVENT          AERO_ADDR(0x8006A27Cu, 0x8006AD0Cu)
#define QUEUE_NEXT_EVENT          AERO_ADDR(0x8006A3A0u, 0x8006AE30u)
#define QUEUE_NEW                 AERO_ADDR(0x8006A42Cu, 0x8006AEBCu)
#define SYNTH_ADD_PLAYER          AERO_ADDR(0x8006A4A0u, 0x8006AF30u)
#define SYNTH_STOP_VOICE          AERO_ADDR(0x8006A4F0u, 0x8006AF80u)
#define SYNTH_FREE_VOICE          AERO_ADDR(0x8006A570u, 0x8006B000u)
#define SYNTH_SET_VOLUME          AERO_ADDR(0x8006A620u, 0x8006B0B0u)
#define SYNTH_SET_PITCH           AERO_ADDR(0x8006A6C0u, 0x8006B150u)
#define SYNTH_ALLOCATE_VOICE      AERO_ADDR(0x8006A838u, 0x8006B2C8u)
#define SYNTH_START_VOICE         AERO_ADDR(0x8006A980u, 0x8006B410u)
#define SYNTH_SET_EFFECT_MIX      AERO_ADDR(0x8006AA70u, 0x8006B500u)
#define SYNTH_ALLOCATE_PARAMETER  AERO_ADDR(0x80068100u, 0x80068B90u)
#define SET_INTERRUPT_MASK        AERO_ADDR(0x8006AB10u, 0x8006B5A0u)
#define HANDLE_PLAYER_EVENTS      AERO_ADDR(0x80004DBCu, 0x80004FFCu)

enum {
    CONFIG_VOICE_COUNT = 0x00,
    CONFIG_EVENT_COUNT = 0x04,
    CONFIG_CHANNEL_COUNT = 0x08,
    CONFIG_HEAP = 0x0C,
    CONFIG_START_OSCILLATOR = 0x10,
    CONFIG_UPDATE_OSCILLATOR = 0x14,
    CONFIG_STOP_OSCILLATOR = 0x18,

    PLAYER_NEXT = 0x00,
    PLAYER_CLIENT = 0x04,
    PLAYER_HANDLER = 0x08,
    PLAYER_SYNTHESIZER = 0x14,
    PLAYER_SEQUENCE = 0x18,
    PLAYER_TIME = 0x1C,
    PLAYER_BANK = 0x20,
    PLAYER_TICK_LENGTH = 0x24,
    PLAYER_NEXT_DELTA = 0x28,
    PLAYER_STATE = 0x2C,
    PLAYER_CHANNEL_MASK = 0x30,
    PLAYER_VOLUME = 0x32,
    PLAYER_FIELD_34 = 0x34,
    PLAYER_EVENT = 0x38,
    PLAYER_QUEUE = 0x48,
    PLAYER_QUEUE_FIRST = 0x50,
    PLAYER_FRAME_TIME = 0x5C,
    PLAYER_CHANNELS = 0x60,
    PLAYER_VOICES = 0x64,
    PLAYER_LAST_VOICE = 0x68,
    PLAYER_FREE_VOICES = 0x6C,
    PLAYER_START_OSCILLATOR = 0x70,
    PLAYER_UPDATE_OSCILLATOR = 0x74,
    PLAYER_STOP_OSCILLATOR = 0x78,

    PLAYER_STOPPED = 0,
    PLAYER_PLAYING = 1,
    PLAYER_STOPPING = 2,

    DEFAULT_TICK_LENGTH = 0x1E8,
    DEFAULT_FRAME_TIME = 16000,
    FULL_VOLUME = 0x7FFF,
    NOTE_KILL_TIME = 50000,
    LATEST_TIME = 0x7FFFFFFF,

    CHANNEL_SIZE = 0x10,
    CHANNEL_INSTRUMENT = 0x00,
    CHANNEL_BEND_RANGE = 0x04,
    CHANNEL_PAN = 0x07,
    CHANNEL_PRIORITY = 0x08,
    CHANNEL_VOLUME = 0x09,
    CHANNEL_EFFECT_MIX = 0x0A,
    CHANNEL_PEDAL = 0x0B,
    CHANNEL_BEND = 0x0C,

    VOICE_SIZE = 0x38,
    VOICE_NEXT = 0x00,
    VOICE_SYNTH = 0x04,
    VOICE_SOUND = 0x20,
    VOICE_ENVELOPE_END = 0x24,
    VOICE_PITCH = 0x28,
    VOICE_VIBRATO = 0x2C,
    VOICE_ENVELOPE_GAIN = 0x30,
    VOICE_CHANNEL = 0x31,
    VOICE_VELOCITY = 0x33,
    VOICE_ENVELOPE_PHASE = 0x34,
    VOICE_PHASE = 0x35,
    VOICE_TREMOLO = 0x36,
    VOICE_OSCILLATORS = 0x37,
    SYNTH_VOICE_PHYSICAL = 0x08,
    SYNTH_VOICE_OWNER = 0x10,

    PHASE_HELD = 0,
    PHASE_HELD_WITH_PEDAL = 2,
    PHASE_RELEASED = 3,
    PHASE_PEDAL_ONLY = 4,
    ENVELOPE_ATTACK = 0,
    ENVELOPE_DECAY = 1,
    ENVELOPE_RELEASE = 3,
    TREMOLO_ACTIVE = 1,
    VIBRATO_ACTIVE = 2,

    EVENT_TYPE = 0x00,
    EVENT_VOICE = 0x04,
    EVENT_OSCILLATOR = 0x08,
    EVENT_OSCILLATOR_CHANNEL = 0x0C,
    EVENT_ENVELOPE_TIME = 0x08,
    EVENT_ENVELOPE_GAIN = 0x0C,
    EVENT_VALUE = 0x04,
    EVENT_PRIORITY = 0x05,
    EVENT_STATUS = 0x08,
    EVENT_FIRST_DATA = 0x09,
    EVENT_SECOND_DATA = 0x0A,
    EVENT_DURATION = 0x0C,
    EVENT_TEMPO = 0x0B,

    QUEUED_NEXT = 0x00,
    QUEUED_PREVIOUS = 0x04,
    QUEUED_DELTA = 0x08,
    QUEUED_TYPE = 0x0C,
    QUEUED_SIZE = 0x1C,
    QUEUE_FIRST = 0x08,

    MIDI_STATUS_MASK = 0xF0,
    MIDI_CHANNEL_MASK = 0x0F,
    MIDI_NOTE_OFF = 0x80,
    MIDI_NOTE_ON = 0x90,
    MIDI_KEY_PRESSURE = 0xA0,
    MIDI_CONTROL = 0xB0,
    MIDI_PROGRAM = 0xC0,
    MIDI_CHANNEL_PRESSURE = 0xD0,
    MIDI_PITCH_BEND = 0xE0,
    MIDI_META = 0xFF,
    META_TEMPO = 0x51,
    CONTROL_VOLUME = 0x07,
    CONTROL_PAN = 0x0A,
    CONTROL_PRIORITY = 0x10,
    CONTROL_PEDAL = 0x40,
    CONTROL_EFFECT_MIX = 0x5B,
    PEDAL_DOWN = 0x40,
    BEND_CENTER = 0x2000,
};

typedef enum {
    EVENT_SEQUENCE = 0,
    EVENT_MIDI = 1,
    EVENT_SEQUENCE_MIDI = 2,
    EVENT_TEMPO_CHANGE = 3,
    EVENT_SEQUENCE_END = 4,
    EVENT_NOTE_END = 5,
    EVENT_ENVELOPE = 6,
    EVENT_META = 7,
    EVENT_FRAME = 9,
    EVENT_SET_VOLUME = 10,
    EVENT_SET_PRIORITY = 12,
    EVENT_SET_SEQUENCE = 13,
    EVENT_SET_BANK = 14,
    EVENT_PLAY = 15,
    EVENT_STOP = 16,
    EVENT_STOPPING = 17,
    EVENT_LOOP_START = 18,
    EVENT_LOOP_END = 19,
    EVENT_LOOP_COUNT = 20,
    EVENT_NOTE_OFF = 21,
    EVENT_TREMOLO = 22,
    EVENT_VIBRATO = 23,
} PlayerEvent;

static gpr synthesizer_of(uint8_t* rdram, gpr player) {
    return MEM_W(PLAYER_SYNTHESIZER, player);
}

static gpr channel_of(uint8_t* rdram, gpr player, uint32_t channel) {
    return ADD32(MEM_W(PLAYER_CHANNELS, player), channel * CHANNEL_SIZE);
}

static gpr synth_voice(gpr voice) {
    return ADD32(voice, VOICE_SYNTH);
}

static void post_event(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event, int32_t delta) {
    aero_guest_call(rdram, ctx, QUEUE_POST_EVENT, ADD32(player, PLAYER_QUEUE), event, delta, 0);
}

static int16_t voice_volume(uint8_t* rdram, recomp_context* ctx, gpr voice, gpr player) {
    return (int16_t)aero_guest_result(rdram, ctx, SEQUENCER_VOICE_VOLUME, voice, player, 0, 0);
}

static uint8_t voice_pan(uint8_t* rdram, recomp_context* ctx, gpr voice, gpr player) {
    return (uint8_t)aero_guest_result(rdram, ctx, SEQUENCER_VOICE_PAN, voice, player, 0, 0);
}

static void update_voice_volume(uint8_t* rdram, recomp_context* ctx, gpr player, gpr voice) {
    const int16_t volume = voice_volume(rdram, ctx, voice, player);
    const gpr delta = aero_guest_result(rdram, ctx, SEQUENCER_VOICE_DELTA, voice, MEM_W(PLAYER_TIME, player), 0, 0);
    aero_guest_call(rdram, ctx, SYNTH_SET_VOLUME, synthesizer_of(rdram, player), synth_voice(voice), volume, delta);
}

static void set_voice_pitch(uint8_t* rdram, recomp_context* ctx, gpr player, gpr voice, float pitch) {
    aero_guest_call(rdram, ctx, SYNTH_SET_PITCH, synthesizer_of(rdram, player), synth_voice(voice),
                    aero_float_to_word(pitch), 0);
}

static void release_voice(uint8_t* rdram, recomp_context* ctx, gpr player, gpr voice) {
    enum { SOUND_ENVELOPE = 0x00, ENVELOPE_RELEASE_TIME = 0x08 };
    const gpr envelope = MEM_W(SOUND_ENVELOPE, MEM_W(VOICE_SOUND, voice));
    aero_guest_call(rdram, ctx, SEQUENCER_RELEASE_VOICE, player, synth_voice(voice),
                    MEM_W(ENVELOPE_RELEASE_TIME, envelope), 0);
}

static void set_tick_length(uint8_t* rdram, gpr player, float tempo) {
    enum { SEQUENCE_QUARTER_NOTES_PER_TICK = 0x08 };
    const gpr sequence = MEM_W(PLAYER_SEQUENCE, player);
    int32_t length = DEFAULT_TICK_LENGTH;
    if (sequence != 0) {
        length = aero_float_to_integer(tempo * aero_guest_load_f32(rdram, sequence, SEQUENCE_QUARTER_NOTES_PER_TICK));
    }
    MEM_W(PLAYER_TICK_LENGTH, player) = length;
}

void aero_set_sequence_tempo(uint8_t* rdram, recomp_context* ctx) {
    set_tick_length(rdram, ctx->r4, aero_word_to_float(ctx->r5));
}

static void link_free_voices(uint8_t* rdram, gpr player, gpr config, gpr voices) {
    MEM_W(PLAYER_FREE_VOICES, player) = 0;
    gpr voice = voices;
    for (int32_t i = 0; i < MEM_W(CONFIG_VOICE_COUNT, config); ++i) {
        MEM_W(VOICE_NEXT, voice) = MEM_W(PLAYER_FREE_VOICES, player);
        MEM_W(PLAYER_FREE_VOICES, player) = (int32_t)voice;
        voice = ADD32(voice, VOICE_SIZE);
    }
    MEM_W(PLAYER_VOICES, player) = 0;
    MEM_W(PLAYER_LAST_VOICE, player) = 0;
}

void aero_init_sequence_player(uint8_t* rdram, recomp_context* ctx, gpr player, gpr config) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    const gpr heap = MEM_W(CONFIG_HEAP, config);
    MEM_W(PLAYER_BANK, player) = 0;
    MEM_W(PLAYER_SEQUENCE, player) = 0;
    MEM_H(PLAYER_CHANNEL_MASK, player) = 0xFF;
    MEM_W(PLAYER_TICK_LENGTH, player) = DEFAULT_TICK_LENGTH;
    MEM_W(PLAYER_NEXT_DELTA, player) = 0;
    MEM_W(PLAYER_STATE, player) = PLAYER_STOPPED;
    MEM_H(PLAYER_VOLUME, player) = FULL_VOLUME;
    MEM_W(PLAYER_FRAME_TIME, player) = DEFAULT_FRAME_TIME;
    MEM_W(PLAYER_TIME, player) = 0;
    MEM_W(PLAYER_SYNTHESIZER, player) = MEM_W(0, SYNTHESIZER);
    MEM_W(PLAYER_START_OSCILLATOR, player) = MEM_W(CONFIG_START_OSCILLATOR, config);
    MEM_W(PLAYER_UPDATE_OSCILLATOR, player) = MEM_W(CONFIG_UPDATE_OSCILLATOR, config);
    MEM_W(PLAYER_STOP_OSCILLATOR, player) = MEM_W(CONFIG_STOP_OSCILLATOR, config);
    MEM_H(PLAYER_EVENT, player) = EVENT_FRAME;
    MEM_B(PLAYER_FIELD_34, player) = MEM_B(CONFIG_CHANNEL_COUNT, config);
    const gpr channels = aero_audio_allocate(rdram, ctx, heap, MEM_BU(CONFIG_CHANNEL_COUNT, config), CHANNEL_SIZE);
    MEM_W(PLAYER_CHANNELS, player) = (int32_t)channels;
    aero_guest_call(rdram, ctx, SEQUENCER_INIT_CHANNELS, player, 0, 0, 0);
    const gpr voices = aero_audio_allocate(rdram, ctx, heap, MEM_W(CONFIG_VOICE_COUNT, config), VOICE_SIZE);
    link_free_voices(rdram, player, config, voices);
    const gpr events = aero_audio_allocate(rdram, ctx, heap, MEM_W(CONFIG_EVENT_COUNT, config), QUEUED_SIZE);
    aero_guest_call(rdram, ctx, QUEUE_NEW, ADD32(player, PLAYER_QUEUE), events, MEM_W(CONFIG_EVENT_COUNT, config), 0);
    MEM_W(PLAYER_NEXT, player) = 0;
    MEM_W(PLAYER_HANDLER, player) = (int32_t)HANDLE_PLAYER_EVENTS;
    MEM_W(PLAYER_CLIENT, player) = (int32_t)player;
    aero_guest_call(rdram, ctx, SYNTH_ADD_PLAYER, MEM_W(0, SYNTHESIZER), player, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_create_sequence_player(uint8_t* rdram, recomp_context* ctx) {
    aero_init_sequence_player(rdram, ctx, ctx->r4, ctx->r5);
}

static void post_next_sequence_event(uint8_t* rdram, recomp_context* ctx, gpr player) {
    enum { FRAME = 0x30, DELTA = 0x1C, EVENT = 0x20 };
    const gpr sequence = MEM_W(PLAYER_SEQUENCE, player);
    if (MEM_W(PLAYER_STATE, player) != PLAYER_PLAYING || sequence == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr ticks = ADD32(ctx->r29, DELTA);
    const gpr event = ADD32(ctx->r29, EVENT);
    if ((int32_t)aero_guest_result(rdram, ctx, AL_SEQUENCE_NEXT_DELTA, sequence, ticks, 0, 0) != 0) {
        MEM_H(EVENT_TYPE, event) = EVENT_SEQUENCE;
        const uint32_t delta = (uint32_t)MEM_W(PLAYER_TICK_LENGTH, player) * (uint32_t)MEM_W(0, ticks);
        post_event(rdram, ctx, player, event, (int32_t)delta);
    }
    ctx->r29 = caller_stack;
}

void aero_post_next_sequence_event(uint8_t* rdram, recomp_context* ctx) {
    post_next_sequence_event(rdram, ctx, ctx->r4);
}

static void choose_initial_phase(uint8_t* rdram, gpr player, uint32_t channel, gpr voice) {
    const int pedal = MEM_BU(CHANNEL_PEDAL, channel_of(rdram, player, channel)) >= PEDAL_DOWN;
    MEM_B(VOICE_PHASE, voice) = pedal ? PHASE_HELD_WITH_PEDAL : PHASE_HELD;
}

static void set_note_pitch(uint8_t* rdram, recomp_context* ctx, gpr voice, gpr sound, uint32_t key) {
    enum { SOUND_KEY_MAP = 0x04, KEY_MAP_BASE = 0x04, KEY_MAP_DETUNE = 0x05, CENTS_PER_KEY = 100 };
    const gpr map = MEM_W(SOUND_KEY_MAP, sound);
    const int32_t keys = (int32_t)key - MEM_BU(KEY_MAP_BASE, map);
    const int16_t cents = (int16_t)(keys * CENTS_PER_KEY + MEM_B(KEY_MAP_DETUNE, map));
    const float ratio = aero_cents_to_ratio(rdram, ctx, cents);
    aero_guest_store_f32(rdram, voice, VOICE_PITCH, ratio);
}

typedef struct { gpr player, voice, state, value, event; } OscillatorStart;

static int32_t start_oscillator(uint8_t* rdram, recomp_context* ctx, const OscillatorStart* start, gpr settings) {
    enum { SETTING_TYPE = 0, SETTING_RATE = 1, SETTING_DEPTH = 2, SETTING_DELAY = 3 };
    const uint32_t type = MEM_BU(SETTING_TYPE, settings);
    if (type == 0) return 0;
    const gpr function = MEM_W(PLAYER_START_OSCILLATOR, start->player);
    if (function == 0) return 0;
    MEM_W(0x10, ctx->r29) = MEM_BU(SETTING_DEPTH, settings);
    const uint32_t rate = MEM_BU(SETTING_RATE, settings);
    MEM_W(0x14, ctx->r29) = MEM_BU(SETTING_DELAY, settings);
    return (int32_t)aero_guest_result(rdram, ctx, (uint32_t)function, start->state, start->value, type, rate);
}

static void start_tremolo(uint8_t* rdram, recomp_context* ctx, const OscillatorStart* start, gpr instrument) {
    enum { INSTRUMENT_TREMOLO = 0x04 };
    aero_guest_store_f32(rdram, start->value, 0, 127.0f);
    const int32_t delta = start_oscillator(rdram, ctx, start, ADD32(instrument, INSTRUMENT_TREMOLO));
    if (delta != 0) {
        MEM_H(EVENT_TYPE, start->event) = EVENT_TREMOLO;
        MEM_W(EVENT_VOICE, start->event) = (int32_t)start->voice;
        MEM_W(EVENT_OSCILLATOR, start->event) = MEM_W(0, start->state);
        post_event(rdram, ctx, start->player, start->event, delta);
        MEM_B(VOICE_OSCILLATORS, start->voice) = MEM_BU(VOICE_OSCILLATORS, start->voice) | TREMOLO_ACTIVE;
    }
    MEM_B(VOICE_TREMOLO, start->voice) = (int8_t)aero_float_to_u32(aero_guest_load_f32(rdram, start->value, 0));
}

static void start_vibrato(uint8_t* rdram, recomp_context* ctx, const OscillatorStart* start, gpr instrument,
                          uint32_t channel) {
    enum { INSTRUMENT_VIBRATO = 0x08 };
    aero_guest_store_f32(rdram, start->value, 0, 1.0f);
    const int32_t delta = start_oscillator(rdram, ctx, start, ADD32(instrument, INSTRUMENT_VIBRATO));
    if (delta != 0) {
        MEM_H(EVENT_TYPE, start->event) = EVENT_VIBRATO;
        MEM_W(EVENT_VOICE, start->event) = (int32_t)start->voice;
        MEM_W(EVENT_OSCILLATOR, start->event) = MEM_W(0, start->state);
        MEM_B(EVENT_OSCILLATOR_CHANNEL, start->event) = (int8_t)channel;
        post_event(rdram, ctx, start->player, start->event, delta);
        MEM_B(VOICE_OSCILLATORS, start->voice) = MEM_BU(VOICE_OSCILLATORS, start->voice) | VIBRATO_ACTIVE;
    }
    aero_guest_store_f32(rdram, start->voice, VOICE_VIBRATO, aero_guest_load_f32(rdram, start->value, 0));
}

enum {
    SOUND_ENVELOPE = 0x00,
    SOUND_WAVE_TABLE = 0x08,
    ENVELOPE_ATTACK_TIME = 0x00,
    ENVELOPE_DECAY_TIME = 0x04,
    ENVELOPE_ATTACK_GAIN = 0x0C,
    ENVELOPE_DECAY_GAIN = 0x0D,
};

static int32_t start_voice(uint8_t* rdram, recomp_context* ctx, gpr player, gpr voice, gpr sound, uint32_t channel) {
    const gpr settings = channel_of(rdram, player, channel);
    const float pitch = aero_guest_load_f32(rdram, settings, CHANNEL_BEND) *
                        aero_guest_load_f32(rdram, voice, VOICE_PITCH) *
                        aero_guest_load_f32(rdram, voice, VOICE_VIBRATO);
    const uint8_t effect_mix = MEM_BU(CHANNEL_EFFECT_MIX, settings);
    const uint8_t pan = voice_pan(rdram, ctx, voice, player);
    const int16_t volume = voice_volume(rdram, ctx, voice, player);
    const int32_t attack_time = MEM_W(ENVELOPE_ATTACK_TIME, MEM_W(SOUND_ENVELOPE, sound));
    const uint32_t output = MEM_BU(0, AUDIO_OUTPUT_MODE);
    if (output == OUTPUT_STEREO || output == OUTPUT_MONO) {
        MEM_W(0x10, ctx->r29) = volume;
        MEM_W(0x14, ctx->r29) = output == OUTPUT_STEREO ? pan : PAN_CENTER;
        MEM_W(0x18, ctx->r29) = effect_mix;
        MEM_W(0x1C, ctx->r29) = attack_time;
        aero_guest_call(rdram, ctx, SYNTH_START_VOICE, synthesizer_of(rdram, player), synth_voice(voice),
                        MEM_W(SOUND_WAVE_TABLE, sound), aero_float_to_word(pitch));
    }
    return attack_time;
}

static void schedule_decay(uint8_t* rdram, recomp_context* ctx, gpr player, gpr voice, gpr sound, gpr event,
                           int32_t attack_time) {
    MEM_H(EVENT_TYPE, event) = EVENT_ENVELOPE;
    MEM_W(EVENT_VOICE, event) = (int32_t)synth_voice(voice);
    MEM_B(EVENT_ENVELOPE_GAIN, event) = MEM_B(ENVELOPE_DECAY_GAIN, MEM_W(SOUND_ENVELOPE, sound));
    MEM_W(EVENT_ENVELOPE_TIME, event) = MEM_W(ENVELOPE_DECAY_TIME, MEM_W(SOUND_ENVELOPE, sound));
    post_event(rdram, ctx, player, event, attack_time);
}

static void schedule_note_off(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, gpr event, uint32_t key,
                              uint32_t channel) {
    if (MEM_W(EVENT_DURATION, note) == 0) return;
    MEM_H(EVENT_TYPE, event) = EVENT_NOTE_OFF;
    MEM_B(EVENT_STATUS, event) = (int8_t)(channel | MIDI_NOTE_OFF);
    MEM_B(EVENT_SECOND_DATA, event) = 0;
    MEM_B(EVENT_FIRST_DATA, event) = (int8_t)key;
    const uint32_t delta = (uint32_t)MEM_W(PLAYER_TICK_LENGTH, player) * (uint32_t)MEM_W(EVENT_DURATION, note);
    post_event(rdram, ctx, player, event, (int32_t)delta);
}

static void play_note(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, gpr voice, gpr sound, uint32_t key,
                      uint32_t channel) {
    enum { STATE = 0x6C, VALUE = 0x74, EVENT = 0x9C };
    const OscillatorStart start = {
        player, voice, ADD32(ctx->r29, STATE), ADD32(ctx->r29, VALUE), ADD32(ctx->r29, EVENT),
    };
    MEM_B(VOICE_ENVELOPE_PHASE, voice) = ENVELOPE_ATTACK;
    MEM_W(VOICE_SOUND, voice) = (int32_t)sound;
    choose_initial_phase(rdram, player, channel, voice);
    set_note_pitch(rdram, ctx, voice, sound, key);
    MEM_B(VOICE_ENVELOPE_GAIN, voice) = MEM_B(ENVELOPE_ATTACK_GAIN, MEM_W(SOUND_ENVELOPE, sound));
    const uint32_t attack_time = (uint32_t)MEM_W(ENVELOPE_ATTACK_TIME, MEM_W(SOUND_ENVELOPE, sound));
    MEM_B(VOICE_OSCILLATORS, voice) = 0;
    MEM_W(VOICE_ENVELOPE_END, voice) = (int32_t)((uint32_t)MEM_W(PLAYER_TIME, player) + attack_time);
    const gpr instrument = MEM_W(CHANNEL_INSTRUMENT, channel_of(rdram, player, channel));
    start_tremolo(rdram, ctx, &start, instrument);
    start_vibrato(rdram, ctx, &start, instrument, channel);
    const int32_t decay_start = start_voice(rdram, ctx, player, voice, sound, channel);
    schedule_decay(rdram, ctx, player, voice, sound, start.event, decay_start);
    schedule_note_off(rdram, ctx, player, note, start.event, key, channel);
}

enum { MIDI_FRAME = 0xC8, STACKED_KEY = 0xBA, STACKED_CHANNEL = 0xBB };

static void note_on(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, uint32_t key, uint32_t velocity,
                    uint32_t channel) {
    enum { VOICE_CONFIG = 0x84, CONFIG_PRIORITY = 0, CONFIG_EFFECT_BUS = 2, CONFIG_UNITY_PITCH = 4 };
    if (MEM_W(PLAYER_STATE, player) != PLAYER_PLAYING) return;
    MEM_B(STACKED_CHANNEL, ctx->r29) = (int8_t)channel;
    const gpr sound = aero_guest_result(rdram, ctx, SEQUENCER_LOOKUP_SOUND, player, key, velocity, channel);
    if (sound == 0) return;
    const gpr voice_config = ADD32(ctx->r29, VOICE_CONFIG);
    MEM_H(CONFIG_PRIORITY, voice_config) = MEM_BU(CHANNEL_PRIORITY, channel_of(rdram, player, channel));
    MEM_H(CONFIG_EFFECT_BUS, voice_config) = 0;
    MEM_B(CONFIG_UNITY_PITCH, voice_config) = 0;
    const gpr voice = aero_guest_result(rdram, ctx, SEQUENCER_MAP_VOICE, player, key, velocity, channel);
    if (voice == 0) return;
    aero_guest_call(rdram, ctx, SYNTH_ALLOCATE_VOICE, synthesizer_of(rdram, player), synth_voice(voice), voice_config,
                    0);
    play_note(rdram, ctx, player, note, voice, sound, key, channel);
}

static gpr find_voice(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t key, uint32_t channel) {
    return aero_guest_result(rdram, ctx, SEQUENCER_LOOKUP_VOICE, player, key, channel, 0);
}

static void note_off(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t key, uint32_t channel) {
    const gpr voice = find_voice(rdram, ctx, player, key, channel);
    if (voice == 0) return;
    if (MEM_BU(VOICE_PHASE, voice) == PHASE_HELD_WITH_PEDAL) {
        MEM_B(VOICE_PHASE, voice) = PHASE_PEDAL_ONLY;
        return;
    }
    MEM_B(VOICE_PHASE, voice) = PHASE_RELEASED;
    release_voice(rdram, ctx, player, voice);
}

static void set_velocity(uint8_t* rdram, recomp_context* ctx, gpr player, gpr voice, uint32_t velocity) {
    MEM_B(VOICE_VELOCITY, voice) = (int8_t)velocity;
    update_voice_volume(rdram, ctx, player, voice);
}

static void change_pedal(uint8_t* rdram, recomp_context* ctx, gpr player, gpr voice, uint32_t pedal) {
    const uint32_t phase = MEM_BU(VOICE_PHASE, voice);
    if (phase == PHASE_RELEASED) return;
    if (pedal >= PEDAL_DOWN) {
        if (phase == PHASE_HELD) MEM_B(VOICE_PHASE, voice) = PHASE_HELD_WITH_PEDAL;
    } else if (phase == PHASE_HELD_WITH_PEDAL) {
        MEM_B(VOICE_PHASE, voice) = PHASE_HELD;
    } else if (phase == PHASE_PEDAL_ONLY) {
        MEM_B(VOICE_PHASE, voice) = PHASE_RELEASED;
        release_voice(rdram, ctx, player, voice);
    }
}

static void write_voice_pan(uint8_t* rdram, recomp_context* ctx, gpr synthesizer, gpr voice, uint32_t pan) {
    enum {
        PHYSICAL_FILTER = 0x0C,
        PHYSICAL_OFFSET = 0xD8,
        SYNTH_TIME = 0x1C,
        FILTER_SET_PARAMETER = 0x08,
        FILTER_ADD_UPDATE = 3,
        PARAMETER_NEXT = 0x00,
        PARAMETER_TIME = 0x04,
        PARAMETER_TYPE = 0x08,
        PARAMETER_DATA = 0x0C,
        PARAMETER_PAN = 12,
    };
    if (MEM_W(SYNTH_VOICE_PHYSICAL, voice) == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr parameter = aero_guest_result(rdram, ctx, SYNTH_ALLOCATE_PARAMETER, 0, 0, 0, 0);
    if (parameter != 0) {
        const uint32_t offset = (uint32_t)MEM_W(PHYSICAL_OFFSET, MEM_W(SYNTH_VOICE_PHYSICAL, voice));
        const uint32_t time = (uint32_t)MEM_W(SYNTH_TIME, synthesizer);
        MEM_H(PARAMETER_TYPE, parameter) = PARAMETER_PAN;
        MEM_W(PARAMETER_TIME, parameter) = (int32_t)(time + offset);
        const uint32_t output = MEM_BU(0, AUDIO_OUTPUT_MODE);
        if (output == OUTPUT_STEREO) {
            MEM_W(PARAMETER_DATA, parameter) = (int32_t)pan;
        } else if (output == OUTPUT_MONO) {
            MEM_W(PARAMETER_DATA, parameter) = PAN_CENTER;
        }
        MEM_W(PARAMETER_NEXT, parameter) = 0;
        const gpr filter = MEM_W(PHYSICAL_FILTER, MEM_W(SYNTH_VOICE_PHYSICAL, voice));
        aero_guest_call(rdram, ctx, (uint32_t)MEM_W(FILTER_SET_PARAMETER, filter), filter, FILTER_ADD_UPDATE,
                        parameter, 0);
    }
    ctx->r29 = caller_stack;
}

void aero_set_voice_pan(uint8_t* rdram, recomp_context* ctx) {
    write_voice_pan(rdram, ctx, ctx->r4, ctx->r5, (uint8_t)ctx->r6);
}

static void refresh_voice_pan(uint8_t* rdram, recomp_context* ctx, gpr player, gpr voice) {
    const uint8_t pan = voice_pan(rdram, ctx, voice, player);
    const uint32_t output = MEM_BU(0, AUDIO_OUTPUT_MODE);
    if (output == OUTPUT_STEREO) {
        write_voice_pan(rdram, ctx, synthesizer_of(rdram, player), synth_voice(voice), pan);
    } else if (output == OUTPUT_MONO) {
        write_voice_pan(rdram, ctx, synthesizer_of(rdram, player), synth_voice(voice), PAN_CENTER);
    }
}

static void store_control(uint8_t* rdram, gpr player, uint32_t channel, uint32_t control, uint32_t value) {
    switch (control) {
        case CONTROL_VOLUME:
            MEM_B(CHANNEL_VOLUME, channel_of(rdram, player, channel)) = (int8_t)value;
            break;
        case CONTROL_PAN:
            if (MEM_BU(0, AUDIO_OUTPUT_MODE) == OUTPUT_STEREO || value != PAN_CENTER) {
                MEM_B(CHANNEL_PAN, channel_of(rdram, player, channel)) = (int8_t)value;
            }
            break;
        case CONTROL_PRIORITY:
            MEM_B(CHANNEL_PRIORITY, channel_of(rdram, player, channel)) = (int8_t)value;
            break;
        case CONTROL_PEDAL:
            MEM_B(CHANNEL_PEDAL, channel_of(rdram, player, channel)) = (int8_t)value;
            break;
        case CONTROL_EFFECT_MIX:
            MEM_B(CHANNEL_EFFECT_MIX, channel_of(rdram, player, channel)) = (int8_t)value;
            break;
        default:
            break;
    }
}

static void apply_control(uint8_t* rdram, recomp_context* ctx, gpr player, gpr voice, uint32_t control,
                          uint32_t value) {
    switch (control) {
        case CONTROL_VOLUME:
            if (MEM_BU(VOICE_ENVELOPE_PHASE, voice) != ENVELOPE_RELEASE) update_voice_volume(rdram, ctx, player, voice);
            break;
        case CONTROL_PAN:
            refresh_voice_pan(rdram, ctx, player, voice);
            break;
        case CONTROL_PEDAL:
            change_pedal(rdram, ctx, player, voice, value);
            break;
        case CONTROL_EFFECT_MIX:
            aero_guest_call(rdram, ctx, SYNTH_SET_EFFECT_MIX, synthesizer_of(rdram, player), synth_voice(voice), value,
                            0);
            break;
        default:
            break;
    }
}

static int control_affects_voices(uint32_t control) {
    return control == CONTROL_VOLUME || control == CONTROL_PAN || control == CONTROL_PEDAL ||
           control == CONTROL_EFFECT_MIX;
}

static void change_control(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel, uint32_t control,
                           uint32_t value) {
    store_control(rdram, player, channel, control, value);
    if (!control_affects_voices(control)) return;
    for (gpr voice = MEM_W(PLAYER_VOICES, player); voice != 0; voice = MEM_W(VOICE_NEXT, voice)) {
        if (MEM_BU(VOICE_CHANNEL, voice) == channel) apply_control(rdram, ctx, player, voice, control, value);
    }
}

static void change_program(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel, uint32_t program) {
    enum { BANK_INSTRUMENT_COUNT = 0x00, BANK_INSTRUMENTS = 0x0C };
    const gpr bank = MEM_W(PLAYER_BANK, player);
    if ((int32_t)program >= MEM_H(BANK_INSTRUMENT_COUNT, bank)) return;
    const gpr instrument = MEM_W(BANK_INSTRUMENTS + program * 4, bank);
    aero_guest_call(rdram, ctx, SEQUENCER_SET_INSTRUMENT, player, instrument, channel, 0);
}

static void change_channel_pressure(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel,
                                    uint32_t velocity) {
    for (gpr voice = MEM_W(PLAYER_VOICES, player); voice != 0; voice = MEM_W(VOICE_NEXT, voice)) {
        if (MEM_BU(VOICE_CHANNEL, voice) == channel) set_velocity(rdram, ctx, player, voice, velocity);
    }
}

static void bend_pitch(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel, uint32_t low,
                       uint32_t high) {
    const int32_t range = MEM_H(CHANNEL_BEND_RANGE, channel_of(rdram, player, channel));
    const int32_t cents = range * ((int32_t)(high << 7) + (int32_t)low - BEND_CENTER) / BEND_CENTER;
    MEM_B(STACKED_CHANNEL, ctx->r29) = (int8_t)channel;
    const float bend = aero_cents_to_ratio(rdram, ctx, cents);
    aero_guest_store_f32(rdram, channel_of(rdram, player, channel), CHANNEL_BEND, bend);
    for (gpr voice = MEM_W(PLAYER_VOICES, player); voice != 0; voice = MEM_W(VOICE_NEXT, voice)) {
        if (MEM_BU(VOICE_CHANNEL, voice) != channel) continue;
        const float pitch = aero_guest_load_f32(rdram, voice, VOICE_PITCH) * bend *
                            aero_guest_load_f32(rdram, voice, VOICE_VIBRATO);
        set_voice_pitch(rdram, ctx, player, voice, pitch);
    }
}

static void handle_midi(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    const gpr caller_stack = aero_guest_enter(ctx, MIDI_FRAME);
    const uint32_t status = MEM_BU(EVENT_STATUS, event);
    const uint32_t channel = status & MIDI_CHANNEL_MASK;
    const uint32_t first = MEM_BU(EVENT_FIRST_DATA, event);
    const uint32_t second = MEM_BU(EVENT_SECOND_DATA, event);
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
            const gpr voice = find_voice(rdram, ctx, player, first, channel);
            if (voice != 0) set_velocity(rdram, ctx, player, voice, second);
            break;
        }
        case MIDI_CONTROL:
            change_control(rdram, ctx, player, channel, first, second);
            break;
        case MIDI_PROGRAM:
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
    enum { MASK_NONE = 1 };
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const gpr mask = aero_guest_result(rdram, ctx, SET_INTERRUPT_MASK, MASK_NONE, 0, 0, 0);
    for (gpr node = ADD32(queue, QUEUE_FIRST); node != 0; node = MEM_W(QUEUED_NEXT, node)) {
        const gpr next = MEM_W(QUEUED_NEXT, node);
        if (next == 0) {
            aero_guest_call(rdram, ctx, AL_LINK, item, node, 0, 0);
            break;
        }
        const int32_t delta = MEM_W(QUEUED_DELTA, item);
        const int32_t next_delta = MEM_W(QUEUED_DELTA, next);
        if (delta < next_delta) {
            MEM_W(QUEUED_DELTA, next) = (int32_t)((uint32_t)next_delta - (uint32_t)delta);
            aero_guest_call(rdram, ctx, AL_LINK, item, node, 0, 0);
            break;
        }
        MEM_W(QUEUED_DELTA, item) = (int32_t)((uint32_t)delta - (uint32_t)next_delta);
    }
    aero_guest_call(rdram, ctx, SET_INTERRUPT_MASK, mask, 0, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_requeue_sequence_event(uint8_t* rdram, recomp_context* ctx) {
    requeue_event(rdram, ctx, ctx->r4, ctx->r5);
}

static gpr take_pending_note_offs(uint8_t* rdram, recomp_context* ctx, gpr player) {
    gpr taken = 0;
    uint32_t time = 0;
    gpr next;
    for (gpr item = MEM_W(PLAYER_QUEUE_FIRST, player); item != 0; item = next) {
        const int32_t type = MEM_H(QUEUED_TYPE, item);
        time += (uint32_t)MEM_W(QUEUED_DELTA, item);
        next = MEM_W(QUEUED_NEXT, item);
        if (type != EVENT_NOTE_OFF) continue;
        const uint32_t due = time;
        aero_guest_call(rdram, ctx, AL_UNLINK, item, 0, 0, 0);
        if (taken != 0) {
            aero_guest_call(rdram, ctx, AL_LINK, item, taken, 0, 0);
        } else {
            MEM_W(QUEUED_NEXT, item) = 0;
            MEM_W(QUEUED_PREVIOUS, item) = 0;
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
    if (MEM_BU(EVENT_STATUS, event) != MIDI_META || MEM_BU(EVENT_FIRST_DATA, event) != META_TEMPO) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x38);
    const int32_t tempo = MEM_BU(EVENT_TEMPO, event) << 16 | MEM_BU(EVENT_TEMPO + 1, event) << 8 |
                          MEM_BU(EVENT_TEMPO + 2, event);
    const int32_t old_length = MEM_W(PLAYER_TICK_LENGTH, player);
    set_tick_length(rdram, player, (float)tempo);
    gpr next;
    for (gpr item = take_pending_note_offs(rdram, ctx, player); item != 0; item = next) {
        const uint32_t new_length = (uint32_t)MEM_W(PLAYER_TICK_LENGTH, player);
        next = MEM_W(QUEUED_NEXT, item);
        const uint32_t ticks = (uint32_t)(MEM_W(QUEUED_DELTA, item) / old_length);
        MEM_W(QUEUED_DELTA, item) = (int32_t)(new_length * ticks);
        requeue_event(rdram, ctx, ADD32(player, PLAYER_QUEUE), item);
    }
    ctx->r29 = caller_stack;
}

void aero_change_sequence_tempo(uint8_t* rdram, recomp_context* ctx) {
    change_tempo(rdram, ctx, ctx->r4, ctx->r5);
}

static void begin_stopping(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    MEM_W(PLAYER_STATE, player) = PLAYER_STOPPING;
    MEM_H(EVENT_TYPE, event) = EVENT_STOP;
    post_event(rdram, ctx, player, event, LATEST_TIME);
}

static void read_sequence_event(uint8_t* rdram, recomp_context* ctx, gpr player) {
    enum { FRAME = 0x38, EVENT = 0x28 };
    const gpr sequence = MEM_W(PLAYER_SEQUENCE, player);
    if (sequence == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr event = ADD32(ctx->r29, EVENT);
    aero_guest_call(rdram, ctx, AL_SEQUENCE_NEXT_EVENT, sequence, event, 0, 0);
    switch (MEM_H(EVENT_TYPE, event)) {
        case EVENT_MIDI:
            handle_midi(rdram, ctx, player, event);
            post_next_sequence_event(rdram, ctx, player);
            break;
        case EVENT_TEMPO_CHANGE:
            change_tempo(rdram, ctx, player, event);
            post_next_sequence_event(rdram, ctx, player);
            break;
        case EVENT_SEQUENCE_END:
            begin_stopping(rdram, ctx, player, event);
            break;
        case EVENT_LOOP_START:
        case EVENT_LOOP_END:
        case EVENT_LOOP_COUNT:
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

static void free_voice(uint8_t* rdram, recomp_context* ctx, gpr player, gpr voice, gpr synth) {
    aero_guest_call(rdram, ctx, SYNTH_STOP_VOICE, synthesizer_of(rdram, player), synth, 0, 0);
    aero_guest_call(rdram, ctx, SYNTH_FREE_VOICE, synthesizer_of(rdram, player), synth, 0, 0);
    if (voice == 0) voice = MEM_W(SYNTH_VOICE_OWNER, synth);
    if (MEM_BU(VOICE_OSCILLATORS, voice) != 0) {
        aero_guest_call(rdram, ctx, SEQUENCER_STOP_OSCILLATOR, player, voice, 0, 0);
    }
    aero_guest_call(rdram, ctx, SEQUENCER_UNMAP_VOICE, player, synth, 0, 0);
}

static void advance_envelope(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    const gpr synth = MEM_W(EVENT_VOICE, event);
    const gpr voice = MEM_W(SYNTH_VOICE_OWNER, synth);
    if (MEM_BU(VOICE_ENVELOPE_PHASE, voice) == ENVELOPE_ATTACK) MEM_B(VOICE_ENVELOPE_PHASE, voice) = ENVELOPE_DECAY;
    const int32_t delta = MEM_W(EVENT_ENVELOPE_TIME, event);
    MEM_W(VOICE_ENVELOPE_END, voice) = (int32_t)((uint32_t)MEM_W(PLAYER_TIME, player) + (uint32_t)delta);
    MEM_B(VOICE_ENVELOPE_GAIN, voice) = MEM_B(EVENT_ENVELOPE_GAIN, event);
    const int16_t volume = voice_volume(rdram, ctx, voice, player);
    aero_guest_call(rdram, ctx, SYNTH_SET_VOLUME, synthesizer_of(rdram, player), synth, volume, delta);
}

typedef struct { gpr value, event; } HandlerStack;

static int32_t step_oscillator(uint8_t* rdram, recomp_context* ctx, gpr player, gpr oscillator, gpr value) {
    const uint32_t function = (uint32_t)MEM_W(PLAYER_UPDATE_OSCILLATOR, player);
    return (int32_t)aero_guest_result(rdram, ctx, function, oscillator, value, 0, 0);
}

static void advance_tremolo(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event, HandlerStack stack) {
    const gpr oscillator = MEM_W(EVENT_OSCILLATOR, event);
    const gpr voice = MEM_W(EVENT_VOICE, event);
    const int32_t delta = step_oscillator(rdram, ctx, player, oscillator, stack.value);
    MEM_B(VOICE_TREMOLO, voice) = (int8_t)aero_float_to_u32(aero_guest_load_f32(rdram, stack.value, 0));
    update_voice_volume(rdram, ctx, player, voice);
    MEM_H(EVENT_TYPE, stack.event) = EVENT_TREMOLO;
    MEM_W(EVENT_VOICE, stack.event) = (int32_t)voice;
    MEM_W(EVENT_OSCILLATOR, stack.event) = (int32_t)oscillator;
    post_event(rdram, ctx, player, stack.event, delta);
}

static void advance_vibrato(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event, HandlerStack stack) {
    const gpr oscillator = MEM_W(EVENT_OSCILLATOR, event);
    const gpr voice = MEM_W(EVENT_VOICE, event);
    const uint32_t channel = MEM_BU(EVENT_OSCILLATOR_CHANNEL, event);
    const int32_t delta = step_oscillator(rdram, ctx, player, oscillator, stack.value);
    const float vibrato = aero_guest_load_f32(rdram, stack.value, 0);
    const float pitch = aero_guest_load_f32(rdram, voice, VOICE_PITCH);
    aero_guest_store_f32(rdram, voice, VOICE_VIBRATO, vibrato);
    const float bend = aero_guest_load_f32(rdram, channel_of(rdram, player, channel), CHANNEL_BEND);
    set_voice_pitch(rdram, ctx, player, voice, bend * (pitch * vibrato));
    MEM_H(EVENT_TYPE, stack.event) = EVENT_VIBRATO;
    MEM_W(EVENT_VOICE, stack.event) = (int32_t)voice;
    MEM_W(EVENT_OSCILLATOR, stack.event) = (int32_t)oscillator;
    MEM_B(EVENT_OSCILLATOR_CHANNEL, stack.event) = (int8_t)channel;
    post_event(rdram, ctx, player, stack.event, delta);
}

static void change_player_volume(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    MEM_H(PLAYER_VOLUME, player) = MEM_H(EVENT_VALUE, event);
    for (gpr voice = MEM_W(PLAYER_VOICES, player); voice != 0; voice = MEM_W(VOICE_NEXT, voice)) {
        update_voice_volume(rdram, ctx, player, voice);
    }
}

static void finish_stopping(uint8_t* rdram, recomp_context* ctx, gpr player) {
    if (MEM_W(PLAYER_STATE, player) != PLAYER_STOPPING) return;
    for (gpr voice = MEM_W(PLAYER_VOICES, player); voice != 0; voice = MEM_W(PLAYER_VOICES, player)) {
        free_voice(rdram, ctx, player, voice, synth_voice(voice));
    }
    MEM_W(PLAYER_STATE, player) = PLAYER_STOPPED;
}

static void stop_playing(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    static const uint8_t discarded[] = {EVENT_SEQUENCE, EVENT_NOTE_OFF, EVENT_SEQUENCE_MIDI};
    if (MEM_W(PLAYER_STATE, player) != PLAYER_PLAYING) return;
    for (unsigned i = 0; i < sizeof(discarded); ++i) {
        aero_guest_call(rdram, ctx, QUEUE_FLUSH_TYPE, ADD32(player, PLAYER_QUEUE), discarded[i], 0, 0);
    }
    for (gpr voice = MEM_W(PLAYER_VOICES, player); voice != 0; voice = MEM_W(VOICE_NEXT, voice)) {
        const gpr synth = synth_voice(voice);
        const gpr kill = aero_guest_result(rdram, ctx, SEQUENCER_NEEDS_NOTE_KILL, player, synth, NOTE_KILL_TIME, 0);
        if ((int32_t)kill != 0) {
            aero_guest_call(rdram, ctx, SEQUENCER_RELEASE_VOICE, player, synth, NOTE_KILL_TIME, 0);
        }
    }
    begin_stopping(rdram, ctx, player, event);
}

static void change_sequence(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    MEM_W(PLAYER_SEQUENCE, player) = MEM_W(EVENT_VALUE, event);
    set_tick_length(rdram, player, 500000.0f);
    const gpr bank = MEM_W(PLAYER_BANK, player);
    if (bank != 0) aero_guest_call(rdram, ctx, SEQUENCER_INIT_BANK, player, bank, 0, 0);
}

static void handle_player_event(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event, HandlerStack stack) {
    switch (MEM_HU(EVENT_TYPE, event)) {
        case EVENT_SEQUENCE:
            read_sequence_event(rdram, ctx, player);
            break;
        case EVENT_FRAME:
            MEM_H(EVENT_TYPE, stack.event) = EVENT_FRAME;
            post_event(rdram, ctx, player, stack.event, MEM_W(PLAYER_FRAME_TIME, player));
            break;
        case EVENT_NOTE_END:
            free_voice(rdram, ctx, player, 0, MEM_W(EVENT_VOICE, event));
            break;
        case EVENT_ENVELOPE:
            advance_envelope(rdram, ctx, player, event);
            break;
        case EVENT_TREMOLO:
            advance_tremolo(rdram, ctx, player, event, stack);
            break;
        case EVENT_VIBRATO:
            advance_vibrato(rdram, ctx, player, event, stack);
            break;
        case EVENT_SEQUENCE_MIDI:
        case EVENT_NOTE_OFF:
            handle_midi(rdram, ctx, player, event);
            break;
        case EVENT_META:
            change_tempo(rdram, ctx, player, event);
            break;
        case EVENT_SET_VOLUME:
            change_player_volume(rdram, ctx, player, event);
            break;
        case EVENT_PLAY:
            if (MEM_W(PLAYER_STATE, player) != PLAYER_PLAYING) {
                MEM_W(PLAYER_STATE, player) = PLAYER_PLAYING;
                post_next_sequence_event(rdram, ctx, player);
            }
            break;
        case EVENT_STOP:
            finish_stopping(rdram, ctx, player);
            break;
        case EVENT_STOPPING:
            stop_playing(rdram, ctx, player, stack.event);
            break;
        case EVENT_SET_PRIORITY: {
            const gpr channel = channel_of(rdram, player, MEM_BU(EVENT_VALUE, event));
            MEM_B(CHANNEL_PRIORITY, channel) = MEM_B(EVENT_PRIORITY, event);
            break;
        }
        case EVENT_SET_SEQUENCE:
            change_sequence(rdram, ctx, player, event);
            break;
        case EVENT_SET_BANK: {
            const gpr bank = MEM_W(EVENT_VALUE, event);
            MEM_W(PLAYER_BANK, player) = (int32_t)bank;
            aero_guest_call(rdram, ctx, SEQUENCER_INIT_BANK, player, bank, 0, 0);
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
    const gpr event = ADD32(player, PLAYER_EVENT);
    const HandlerStack stack = {ADD32(ctx->r29, VALUE), ADD32(ctx->r29, EVENT)};
    int32_t delta;
    do {
        handle_player_event(rdram, ctx, player, event, stack);
        delta = (int32_t)aero_guest_result(rdram, ctx, QUEUE_NEXT_EVENT, ADD32(player, PLAYER_QUEUE), event, 0, 0);
        MEM_W(PLAYER_NEXT_DELTA, player) = delta;
    } while (delta == 0);
    MEM_W(PLAYER_TIME, player) = (int32_t)((uint32_t)MEM_W(PLAYER_TIME, player) + (uint32_t)delta);
    ctx->r2 = delta;
    ctx->r29 = caller_stack;
}

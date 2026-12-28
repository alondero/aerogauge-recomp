#include "aero_audio_list.h"
#include "aero_guest_math.h"
#include "aero_guest_sdk.h"
#include "aero_port_seams.h"

#define CENTS_TO_RATIO       AERO_ADDR(0x80066D00u, 0x80067790u)
#define POST_AUDIO_EVENT     AERO_ADDR(0x8006A27Cu, 0x8006AD0Cu)
#define TAKE_AUDIO_EVENT     AERO_ADDR(0x8006A3A0u, 0x8006AE30u)
#define REMOVE_AUDIO_EVENTS  AERO_ADDR(0x8006A160u, 0x8006ABF0u)
#define STOP_VOICE           AERO_ADDR(0x8006A4F0u, 0x8006AF80u)
#define FREE_VOICE           AERO_ADDR(0x8006A570u, 0x8006B000u)
#define SET_VOICE_VOLUME     AERO_ADDR(0x8006A620u, 0x8006B0B0u)
#define SET_VOICE_PITCH      AERO_ADDR(0x8006A6C0u, 0x8006B150u)
#define ALLOCATE_VOICE       AERO_ADDR(0x8006A838u, 0x8006B2C8u)
#define START_VOICE_WITH     AERO_ADDR(0x8006A980u, 0x8006B410u)
#define SET_VOICE_EFFECT     AERO_ADDR(0x8006AA70u, 0x8006B500u)
#define SET_VOICE_PAN        AERO_ADDR(0x80005FE0u, 0x800062B0u)
#define SET_VOICE_PRIORITY   AERO_ADDR(0x80074010u, 0x80074330u)
#define SEQUENCE_NEXT_DELTA  AERO_ADDR(0x80073E60u, 0x80074180u)
#define SEQUENCE_TICKS       AERO_ADDR(0x80073A28u, 0x80073D48u)
#define SEQUENCE_SEEK        AERO_ADDR(0x80073A0Cu, 0x80073D2Cu)
#define SEQUENCE_READ        AERO_ADDR(0x80073A84u, 0x80073DA4u)

#define ALLOCATE_AUDIO       AERO_ADDR(0x80065B40u, 0x800665D0u)
#define INIT_AUDIO_EVENTS    AERO_ADDR(0x8006A42Cu, 0x8006AEBCu)
#define ADD_SYNTH_PLAYER     AERO_ADDR(0x8006A4A0u, 0x8006AF30u)
#define RUN_SEQUENCE_PLAYER  AERO_ADDR(0x8006983Cu, 0x8006A2CCu)
#define SYNTHESIZER          AERO_GUEST(0x80092E40u, 0x80090D90u)

enum {
    CONFIG_NOTE_COUNT = 0x00,
    CONFIG_EVENT_COUNT = 0x04,
    CONFIG_CHANNEL_COUNT = 0x08,
    CONFIG_OSCILLATOR_FLAGS = 0x09,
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
    PLAYER_TICK_MICROSECONDS = 0x24,
    PLAYER_NEXT_DELTA = 0x28,
    PLAYER_STATE = 0x2C,
    PLAYER_CHANNEL_MASK = 0x30,
    PLAYER_VOLUME = 0x32,
    PLAYER_CHANNEL_COUNT = 0x34,
    PLAYER_OSCILLATOR_FLAGS = 0x35,
    PLAYER_EVENT = 0x38,
    PLAYER_EVENTS = 0x48,
    PLAYER_PENDING_EVENTS = 0x50,
    PLAYER_FRAME_TIME = 0x5C,
    PLAYER_CHANNELS = 0x60,
    PLAYER_FIRST_NOTE = 0x64,
    PLAYER_LAST_NOTE = 0x68,
    PLAYER_FREE_NOTES = 0x6C,
    PLAYER_START_OSCILLATOR = 0x70,
    PLAYER_UPDATE_OSCILLATOR = 0x74,
    PLAYER_STOP_OSCILLATOR = 0x78,
    PLAYER_LOOP_START = 0x7C,
    PLAYER_LOOP_END = 0x80,
    PLAYER_LOOP_COUNT = 0x84,

    CHANNEL_INSTRUMENT = 0x00,
    CHANNEL_BEND_RANGE = 0x04,
    CHANNEL_EFFECT_ID = 0x06,
    CHANNEL_PAN = 0x07,
    CHANNEL_PRIORITY = 0x08,
    CHANNEL_VOLUME = 0x09,
    CHANNEL_EFFECT = 0x0A,
    CHANNEL_SUSTAIN = 0x0B,
    CHANNEL_BEND = 0x0C,
    CHANNEL_SIZE = 0x10,
    PERCUSSION_CHANNEL = 9,

    BANK_COUNT = 0x00,
    BANK_PERCUSSION = 0x08,
    BANK_INSTRUMENTS = 0x0C,

    INSTRUMENT_VOLUME = 0x00,
    INSTRUMENT_PAN = 0x01,
    INSTRUMENT_PRIORITY = 0x02,
    INSTRUMENT_TREMOLO = 0x04,
    INSTRUMENT_VIBRATO = 0x08,
    INSTRUMENT_BEND_RANGE = 0x0C,
    INSTRUMENT_SOUND_COUNT = 0x0E,
    INSTRUMENT_SOUNDS = 0x0C,

    NOTE_NEXT = 0x00,
    NOTE_VOICE = 0x04,
    NOTE_VOICE_OWNER = 0x14,
    NOTE_SOUND = 0x20,
    NOTE_ENVELOPE_END = 0x24,
    NOTE_PITCH = 0x28,
    NOTE_VIBRATO = 0x2C,
    NOTE_ENVELOPE_GAIN = 0x30,
    NOTE_CHANNEL = 0x31,
    NOTE_KEY = 0x32,
    NOTE_VELOCITY = 0x33,
    NOTE_ENVELOPE_PHASE = 0x34,
    NOTE_PHASE = 0x35,
    NOTE_TREMOLO = 0x36,
    NOTE_OSCILLATORS = 0x37,
    VOICE_OWNER = NOTE_VOICE_OWNER - NOTE_VOICE,

    ENVELOPE_ATTACK = 0,
    ENVELOPE_DECAY = 1,
    ENVELOPE_RELEASE = 3,

    PHASE_ON = 0,
    PHASE_SUSTAINED = 2,
    PHASE_RELEASED = 3,
    PHASE_RELEASED_SUSTAINED = 4,

    OSCILLATOR_TREMOLO = 1,
    OSCILLATOR_VIBRATO = 2,

    SOUND_ENVELOPE = 0x00,
    SOUND_KEY_MAP = 0x04,
    SOUND_WAVE = 0x08,
    SOUND_PAN = 0x0C,
    SOUND_VOLUME = 0x0D,
    ENVELOPE_ATTACK_TIME = 0x00,
    ENVELOPE_DECAY_TIME = 0x04,
    ENVELOPE_RELEASE_TIME = 0x08,
    ENVELOPE_ATTACK_VOLUME = 0x0C,
    ENVELOPE_DECAY_VOLUME = 0x0D,

    KEY_VELOCITY_MIN = 0,
    KEY_VELOCITY_MAX = 1,
    KEY_MIN = 2,
    KEY_MAX = 3,
    KEY_BASE = 4,
    KEY_DETUNE = 5,

    SEQUENCE_TICK_RATIO = 0x14,
    MARKER_TICKS = 0x08,

    EVENT_TARGET = 0x04,
    EVENT_VALUE = 0x08,
    EVENT_EXTRA = 0x0C,
    MIDI_STATUS = 0x08,
    MIDI_FIRST = 0x09,
    MIDI_SECOND = 0x0A,
    MIDI_TEMPO = 0x0B,

    EVENT_SEQUENCE = 0,
    EVENT_MIDI = 2,
    EVENT_NOTE_END = 5,
    EVENT_ENVELOPE = 6,
    EVENT_TEMPO = 7,
    EVENT_FRAME = 9,
    EVENT_VOLUME = 10,
    EVENT_LOOP = 11,
    EVENT_PRIORITY = 12,
    EVENT_SET_SEQUENCE = 13,
    EVENT_SET_BANK = 14,
    EVENT_PLAY = 15,
    EVENT_STOPPED = 16,
    EVENT_STOP = 17,
    EVENT_TREMOLO = 22,
    EVENT_VIBRATO = 23,

    READ_MIDI = 1,
    READ_TEMPO = 3,
    READ_END = 4,

    STATE_STOPPED = 0,
    STATE_PLAYING = 1,
    STATE_STOPPING = 2,

    MIDI_CENTER = 64,
    MIDI_MAX = 127,
    MIDI_BEND_CENTER = 0x2000,
    CONTROL_VOLUME = 7,
    CONTROL_PAN = 10,
    CONTROL_PRIORITY = 16,
    CONTROL_SUSTAIN = 64,
    CONTROL_EFFECT = 91,

    DEFAULT_PRIORITY = 5,
    DEFAULT_BEND_RANGE = 200,
    DEFAULT_TICK_MICROSECONDS = 488,
    LATE_ENVELOPE_MICROSECONDS = 1000,
    STOP_FADE_MICROSECONDS = 50000,
};

static gpr channel_state(uint8_t* rdram, gpr player, uint32_t channel) {
    return ADD32(MEM_W(PLAYER_CHANNELS, player), channel * CHANNEL_SIZE);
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
    MEM_B(CHANNEL_EFFECT, channel_state(rdram, player, channel)) = 0;
    MEM_B(CHANNEL_PAN, channel_state(rdram, player, channel)) = MIDI_CENTER;
    MEM_B(CHANNEL_VOLUME, channel_state(rdram, player, channel)) = MIDI_MAX;
    MEM_B(CHANNEL_PRIORITY, channel_state(rdram, player, channel)) = DEFAULT_PRIORITY;
    MEM_B(CHANNEL_SUSTAIN, channel_state(rdram, player, channel)) = 0;
    MEM_H(CHANNEL_BEND_RANGE, channel_state(rdram, player, channel)) = DEFAULT_BEND_RANGE;
    aero_guest_store_f32(rdram, channel_state(rdram, player, channel), CHANNEL_BEND, 1.0f);
}

static void load_bank(uint8_t* rdram, gpr player, gpr bank) {
    gpr slot = ADD32(bank, BANK_INSTRUMENTS);
    while (MEM_W(0, slot) == 0) slot = ADD32(slot, 4);
    const gpr instrument = MEM_W(0, slot);
    uint32_t channel = 0;
    for (; channel < MEM_BU(PLAYER_CHANNEL_COUNT, player); ++channel) {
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
    for (uint32_t channel = 0; channel < MEM_BU(PLAYER_CHANNEL_COUNT, player); ++channel) {
        MEM_W(CHANNEL_INSTRUMENT, channel_state(rdram, player, channel)) = 0;
        reset_channel(rdram, player, channel);
    }
}

static int32_t envelope_remaining(uint8_t* rdram, gpr note, int32_t now) {
    const int32_t remaining = (int32_t)((uint32_t)MEM_W(NOTE_ENVELOPE_END, note) - (uint32_t)now);
    return remaining < 0 ? LATE_ENVELOPE_MICROSECONDS : remaining;
}

void aero_envelope_remaining(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = envelope_remaining(rdram, ctx->r4, (int32_t)ctx->r5);
}

static int16_t note_volume(uint8_t* rdram, gpr note, gpr player) {
    const uint32_t gain = (uint32_t)MEM_BU(NOTE_TREMOLO, note) * MEM_BU(NOTE_VELOCITY, note) *
                              MEM_BU(NOTE_ENVELOPE_GAIN, note) >> 6;
    const int32_t mix = (int32_t)(MEM_BU(CHANNEL_VOLUME, note_channel(rdram, player, note)) *
                                  MEM_BU(SOUND_VOLUME, MEM_W(NOTE_SOUND, note)) * MEM_H(PLAYER_VOLUME, player)) >> 14;
    return (int16_t)(gain * (uint32_t)mix >> 15);
}

static uint32_t note_pan(uint8_t* rdram, gpr note, gpr player) {
    const int32_t pan = MEM_BU(CHANNEL_PAN, note_channel(rdram, player, note)) +
                        MEM_BU(SOUND_PAN, MEM_W(NOTE_SOUND, note)) - MIDI_CENTER;
    return pan < 0 ? 0 : pan > MIDI_MAX ? MIDI_MAX : (uint32_t)pan;
}

void aero_note_volume(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = note_volume(rdram, ctx->r4, ctx->r5); }
void aero_note_pan(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = note_pan(rdram, ctx->r4, ctx->r5); }

static void update_note_volume(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note) {
    const int16_t volume = note_volume(rdram, note, player);
    const int32_t remaining = envelope_remaining(rdram, note, MEM_W(PLAYER_TIME, player));
    aero_guest_call(rdram, ctx, SET_VOICE_VOLUME, MEM_W(PLAYER_SYNTHESIZER, player), ADD32(note, NOTE_VOICE),
                    volume, remaining);
}

static void post_event(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event, int32_t delay) {
    aero_guest_call(rdram, ctx, POST_AUDIO_EVENT, ADD32(player, PLAYER_EVENTS), event, delay, 0);
}

static void release_voice(uint8_t* rdram, recomp_context* ctx, gpr player, gpr voice, int32_t microseconds) {
    enum { FRAME = 0x60, EVENT = 0x50 };
    const gpr note = MEM_W(VOICE_OWNER, voice);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (MEM_BU(NOTE_ENVELOPE_PHASE, note) == ENVELOPE_ATTACK) {
        gpr queued = MEM_W(PLAYER_PENDING_EVENTS, player);
        while (queued != 0) {
            const gpr next = MEM_W(LIST_NEXT, queued);
            if (MEM_H(QUEUED_TYPE, queued) == EVENT_ENVELOPE && MEM_W(QUEUED_TARGET, queued) == (int32_t)voice) {
                aero_queue_discard(rdram, ADD32(player, PLAYER_EVENTS), queued);
            }
            queued = next;
        }
    }
    MEM_B(NOTE_VELOCITY, note) = 0;
    MEM_B(NOTE_ENVELOPE_PHASE, note) = ENVELOPE_RELEASE;
    MEM_B(NOTE_ENVELOPE_GAIN, note) = 0;
    MEM_W(NOTE_ENVELOPE_END, note) = (int32_t)((uint32_t)MEM_W(PLAYER_TIME, player) + (uint32_t)microseconds);
    aero_guest_call(rdram, ctx, SET_VOICE_PRIORITY, MEM_W(PLAYER_SYNTHESIZER, player), voice, 0, 0);
    aero_guest_call(rdram, ctx, SET_VOICE_VOLUME, MEM_W(PLAYER_SYNTHESIZER, player), voice, 0, microseconds);
    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_H(0, event) = EVENT_NOTE_END;
    MEM_W(EVENT_TARGET, event) = (int32_t)voice;
    post_event(rdram, ctx, player, event, microseconds);
    ctx->r29 = caller_stack;
}

void aero_release_note_voice(uint8_t* rdram, recomp_context* ctx) {
    release_voice(rdram, ctx, ctx->r4, ctx->r5, (int32_t)ctx->r6);
}

static int voice_needs_release(uint8_t* rdram, gpr player, gpr voice, int32_t microseconds) {
    int32_t elapsed = 0;
    for (gpr queued = MEM_W(PLAYER_PENDING_EVENTS, player); queued != 0; queued = MEM_W(LIST_NEXT, queued)) {
        elapsed = (int32_t)((uint32_t)elapsed + (uint32_t)MEM_W(QUEUED_DELTA, queued));
        if (MEM_H(QUEUED_TYPE, queued) != EVENT_NOTE_END || MEM_W(QUEUED_TARGET, queued) != (int32_t)voice) continue;
        if (elapsed <= microseconds) return 0;
        aero_queue_discard(rdram, ADD32(player, PLAYER_EVENTS), queued);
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
    for (gpr note = MEM_W(PLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
        if (note != target) {
            previous = note;
            continue;
        }
        if (previous != 0) MEM_W(NOTE_NEXT, previous) = MEM_W(NOTE_NEXT, note);
        else MEM_W(PLAYER_FIRST_NOTE, player) = MEM_W(NOTE_NEXT, note);
        if (MEM_W(PLAYER_LAST_NOTE, player) == (int32_t)note) MEM_W(PLAYER_LAST_NOTE, player) = (int32_t)previous;
        MEM_W(NOTE_NEXT, note) = MEM_W(PLAYER_FREE_NOTES, player);
        MEM_W(PLAYER_FREE_NOTES, player) = (int32_t)note;
        return;
    }
}

void aero_free_note(uint8_t* rdram, recomp_context* ctx) { free_note(rdram, ctx->r4, ctx->r5); }

static gpr allocate_note(uint8_t* rdram, gpr player, uint32_t key, uint32_t velocity, uint32_t channel) {
    const gpr note = MEM_W(PLAYER_FREE_NOTES, player);
    if (note == 0) return 0;
    MEM_W(PLAYER_FREE_NOTES, player) = MEM_W(NOTE_NEXT, note);
    MEM_W(NOTE_NEXT, note) = 0;
    if (MEM_W(PLAYER_FIRST_NOTE, player) == 0) MEM_W(PLAYER_FIRST_NOTE, player) = (int32_t)note;
    else MEM_W(NOTE_NEXT, MEM_W(PLAYER_LAST_NOTE, player)) = (int32_t)note;
    MEM_W(PLAYER_LAST_NOTE, player) = (int32_t)note;
    MEM_B(NOTE_CHANNEL, note) = (int8_t)channel;
    MEM_B(NOTE_KEY, note) = (int8_t)key;
    MEM_B(NOTE_VELOCITY, note) = (int8_t)velocity;
    MEM_W(NOTE_VOICE_OWNER, note) = (int32_t)note;
    return note;
}

void aero_allocate_note(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = allocate_note(rdram, ctx->r4, (uint8_t)ctx->r5, (uint8_t)ctx->r6, (uint8_t)ctx->r7);
}

static gpr find_note(uint8_t* rdram, gpr player, uint32_t key, uint32_t channel) {
    for (gpr note = MEM_W(PLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
        if (MEM_BU(NOTE_KEY, note) != key || MEM_BU(NOTE_CHANNEL, note) != channel) continue;
        const uint32_t phase = MEM_BU(NOTE_PHASE, note);
        if (phase != PHASE_RELEASED && phase != PHASE_RELEASED_SUSTAINED) return note;
    }
    return 0;
}

void aero_find_note(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = find_note(rdram, ctx->r4, (uint8_t)ctx->r5, (uint8_t)ctx->r6);
}

static gpr find_sound(uint8_t* rdram, gpr player, int32_t key, int32_t velocity, uint32_t channel) {
    const gpr instrument = MEM_W(CHANNEL_INSTRUMENT, channel_state(rdram, player, channel));
    int32_t first = 1;
    int32_t last = MEM_H(INSTRUMENT_SOUND_COUNT, instrument);
    while (first <= last) {
        const int32_t middle = (first + last) / 2;
        const gpr sound = MEM_W(INSTRUMENT_SOUNDS + middle * 4, instrument);
        const gpr map = MEM_W(SOUND_KEY_MAP, sound);
        const int below_key = key < MEM_BU(KEY_MIN, map);
        const int above_key = key > MEM_BU(KEY_MAX, map);
        const int below_velocity = velocity < MEM_BU(KEY_VELOCITY_MIN, map);
        const int above_velocity = velocity > MEM_BU(KEY_VELOCITY_MAX, map);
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
    const gpr sequence = MEM_W(PLAYER_SEQUENCE, player);
    if (MEM_W(PLAYER_STATE, player) != STATE_PLAYING || sequence == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr delta = ADD32(ctx->r29, DELTA);
    const gpr event = ADD32(ctx->r29, EVENT);
    if (aero_guest_result(rdram, ctx, SEQUENCE_NEXT_DELTA, sequence, delta, 0, 0) != 0) {
        if (MEM_W(PLAYER_LOOP_COUNT, player) != 0) {
            const gpr ticks = aero_guest_result(rdram, ctx, SEQUENCE_TICKS, sequence, 0, 0, 0);
            const int32_t next = (int32_t)ADD32(ticks, MEM_W(0, delta));
            if (next >= MEM_W(MARKER_TICKS, MEM_W(PLAYER_LOOP_END, player))) {
                aero_guest_call(rdram, ctx, SEQUENCE_SEEK, sequence, MEM_W(PLAYER_LOOP_START, player), 0, 0);
                const int32_t loops = MEM_W(PLAYER_LOOP_COUNT, player);
                if (loops != -1) MEM_W(PLAYER_LOOP_COUNT, player) = (int32_t)((uint32_t)loops - 1);
            }
        }
        MEM_H(0, event) = EVENT_SEQUENCE;
        post_event(rdram, ctx, player, event,
                   (int32_t)((uint32_t)MEM_W(PLAYER_TICK_MICROSECONDS, player) * (uint32_t)MEM_W(0, delta)));
    }
    ctx->r29 = caller_stack;
}

void aero_queue_sequence_event(uint8_t* rdram, recomp_context* ctx) { queue_sequence_event(rdram, ctx, ctx->r4); }

static void set_tick_length(uint8_t* rdram, gpr player, gpr sequence, float beat_microseconds) {
    MEM_W(PLAYER_TICK_MICROSECONDS, player) =
        sequence != 0 ? TRUNC_W_S(beat_microseconds * aero_guest_load_f32(rdram, sequence, SEQUENCE_TICK_RATIO))
                      : DEFAULT_TICK_MICROSECONDS;
}

static void change_tempo(uint8_t* rdram, gpr event, gpr player) {
    enum { META = 0xFF, SET_TEMPO = 0x51 };
    if (MEM_BU(MIDI_STATUS, event) != META || MEM_BU(MIDI_FIRST, event) != SET_TEMPO) return;
    const int32_t tempo = MEM_BU(MIDI_TEMPO, event) << 16 | MEM_BU(MIDI_TEMPO + 1, event) << 8 |
                          MEM_BU(MIDI_TEMPO + 2, event);
    set_tick_length(rdram, player, MEM_W(PLAYER_SEQUENCE, player), (float)tempo);
}

void aero_change_tempo(uint8_t* rdram, recomp_context* ctx) { change_tempo(rdram, ctx->r4, ctx->r5); }

static void stop_oscillators(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x38);
    gpr queued = MEM_W(PLAYER_PENDING_EVENTS, player);
    while (queued != 0) {
        const int16_t type = MEM_H(QUEUED_TYPE, queued);
        const gpr next = MEM_W(LIST_NEXT, queued);
        if ((type == EVENT_TREMOLO || type == EVENT_VIBRATO) && MEM_W(QUEUED_TARGET, queued) == (int32_t)note) {
            ctx->r4 = MEM_W(QUEUED_VALUE, queued);
            LOOKUP_FUNC(MEM_W(PLAYER_STOP_OSCILLATOR, player))(rdram, ctx);
            aero_list_unlink(rdram, queued);
            if (next != 0) {
                MEM_W(QUEUED_DELTA, next) =
                    (int32_t)((uint32_t)MEM_W(QUEUED_DELTA, next) + (uint32_t)MEM_W(QUEUED_DELTA, queued));
            }
            aero_list_insert_after(rdram, queued, ADD32(player, PLAYER_EVENTS));
            const uint32_t finished = type == EVENT_TREMOLO ? OSCILLATOR_TREMOLO : OSCILLATOR_VIBRATO;
            MEM_B(NOTE_OSCILLATORS, note) = (int8_t)(MEM_BU(NOTE_OSCILLATORS, note) & ~finished);
            if (MEM_BU(NOTE_OSCILLATORS, note) == 0) break;
        }
        queued = next;
    }
    ctx->r29 = caller_stack;
}

void aero_stop_oscillators(uint8_t* rdram, recomp_context* ctx) { stop_oscillators(rdram, ctx, ctx->r4, ctx->r5); }

static void start_oscillator(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, gpr settings,
                             int16_t event_type, uint32_t channel, uint32_t flag) {
    enum { OSCILLATOR = 0x84, VALUE = 0x8C, EVENT = 0xB4 };
    const uint32_t shape = MEM_BU(0, settings);
    const gpr callback = MEM_W(PLAYER_START_OSCILLATOR, player);
    if (shape == 0 || callback == 0) return;
    MEM_W(0x10, ctx->r29) = MEM_BU(2, settings);
    MEM_W(0x14, ctx->r29) = MEM_BU(3, settings);
    const int32_t delay = (int32_t)aero_guest_result(rdram, ctx, callback, ADD32(ctx->r29, OSCILLATOR),
                                                     ADD32(ctx->r29, VALUE), shape, MEM_BU(1, settings));
    if (delay == 0) return;
    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_H(0, event) = event_type;
    MEM_W(EVENT_TARGET, event) = (int32_t)note;
    MEM_W(EVENT_VALUE, event) = MEM_W(OSCILLATOR, ctx->r29);
    if (event_type == EVENT_VIBRATO) MEM_B(EVENT_EXTRA, event) = (int8_t)channel;
    post_event(rdram, ctx, player, event, delay);
    MEM_B(NOTE_OSCILLATORS, note) = (int8_t)(MEM_BU(NOTE_OSCILLATORS, note) | flag);
}

static void start_note(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel, uint32_t key,
                       uint32_t velocity) {
    enum { VALUE = 0x8C, VOICE_CONFIG = 0x9C, EVENT = 0xB4 };
    if (MEM_W(PLAYER_STATE, player) != STATE_PLAYING) return;
    const gpr sound = find_sound(rdram, player, (int32_t)key, (int32_t)velocity, channel);
    if (sound == 0) return;
    const gpr config = ADD32(ctx->r29, VOICE_CONFIG);
    MEM_H(0, config) = MEM_BU(CHANNEL_PRIORITY, channel_state(rdram, player, channel));
    MEM_H(2, config) = 0;
    MEM_B(4, config) = 0;
    const gpr note = allocate_note(rdram, player, key, velocity, channel);
    if (note == 0) return;
    const gpr voice = ADD32(note, NOTE_VOICE);
    aero_guest_call(rdram, ctx, ALLOCATE_VOICE, MEM_W(PLAYER_SYNTHESIZER, player), voice, config, 0);

    MEM_W(NOTE_SOUND, note) = (int32_t)sound;
    MEM_B(NOTE_ENVELOPE_PHASE, note) = ENVELOPE_ATTACK;
    const int sustained = MEM_BU(CHANNEL_SUSTAIN, channel_state(rdram, player, channel)) >= MIDI_CENTER;
    MEM_B(NOTE_PHASE, note) = sustained ? PHASE_SUSTAINED : PHASE_ON;
    const gpr map = MEM_W(SOUND_KEY_MAP, sound);
    const int32_t cents = ((int32_t)key - MEM_BU(KEY_BASE, map)) * 100 + MEM_B(KEY_DETUNE, map);
    ctx->r4 = (int16_t)cents;
    LOOKUP_FUNC(CENTS_TO_RATIO)(rdram, ctx);
    aero_guest_store_f32(rdram, note, NOTE_PITCH, ctx->f0.fl);
    MEM_B(NOTE_ENVELOPE_GAIN, note) = (int8_t)MEM_BU(ENVELOPE_ATTACK_VOLUME, MEM_W(SOUND_ENVELOPE, sound));
    const uint32_t attack = (uint32_t)MEM_W(ENVELOPE_ATTACK_TIME, MEM_W(SOUND_ENVELOPE, sound));
    const uint32_t attack_end = (uint32_t)MEM_W(PLAYER_TIME, player) + attack;
    MEM_B(NOTE_OSCILLATORS, note) = 0;
    MEM_W(NOTE_ENVELOPE_END, note) = (int32_t)attack_end;

    const gpr instrument = MEM_W(CHANNEL_INSTRUMENT, channel_state(rdram, player, channel));
    aero_guest_store_f32(rdram, ctx->r29, VALUE, 127.0f);
    start_oscillator(rdram, ctx, player, note, ADD32(instrument, INSTRUMENT_TREMOLO), EVENT_TREMOLO, channel,
                     OSCILLATOR_TREMOLO);
    MEM_B(NOTE_TREMOLO, note) = (int8_t)aero_float_to_u32(aero_guest_load_f32(rdram, ctx->r29, VALUE));
    aero_guest_store_f32(rdram, ctx->r29, VALUE, 1.0f);
    start_oscillator(rdram, ctx, player, note, ADD32(instrument, INSTRUMENT_VIBRATO), EVENT_VIBRATO, channel,
                     OSCILLATOR_VIBRATO);
    MEM_W(NOTE_VIBRATO, note) = MEM_W(VALUE, ctx->r29);

    const gpr state = channel_state(rdram, player, channel);
    const float pitch = aero_guest_load_f32(rdram, state, CHANNEL_BEND) * aero_guest_load_f32(rdram, note, NOTE_PITCH) *
                        aero_guest_load_f32(rdram, note, NOTE_VIBRATO);
    const uint32_t effect = MEM_BU(CHANNEL_EFFECT, state);
    MEM_W(0x10, ctx->r29) = note_volume(rdram, note, player);
    MEM_W(0x14, ctx->r29) = (int32_t)note_pan(rdram, note, player);
    MEM_W(0x18, ctx->r29) = (int32_t)effect;
    MEM_W(0x1C, ctx->r29) = MEM_W(ENVELOPE_ATTACK_TIME, MEM_W(SOUND_ENVELOPE, sound));
    aero_guest_call(rdram, ctx, START_VOICE_WITH, MEM_W(PLAYER_SYNTHESIZER, player), voice, MEM_W(SOUND_WAVE, sound),
                    aero_float_to_word(pitch));

    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_H(0, event) = EVENT_ENVELOPE;
    MEM_W(EVENT_TARGET, event) = (int32_t)voice;
    MEM_B(EVENT_EXTRA, event) = (int8_t)MEM_BU(ENVELOPE_DECAY_VOLUME, MEM_W(SOUND_ENVELOPE, sound));
    MEM_W(EVENT_VALUE, event) = MEM_W(ENVELOPE_DECAY_TIME, MEM_W(SOUND_ENVELOPE, sound));
    post_event(rdram, ctx, player, event, MEM_W(ENVELOPE_ATTACK_TIME, MEM_W(SOUND_ENVELOPE, sound)));
}

static void release_note(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note) {
    MEM_B(NOTE_PHASE, note) = PHASE_RELEASED;
    const gpr envelope = MEM_W(SOUND_ENVELOPE, MEM_W(NOTE_SOUND, note));
    release_voice(rdram, ctx, player, ADD32(note, NOTE_VOICE), MEM_W(ENVELOPE_RELEASE_TIME, envelope));
}

static void end_note(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel, uint32_t key) {
    const gpr note = find_note(rdram, player, key, channel);
    if (note == 0) return;
    if (MEM_BU(NOTE_PHASE, note) == PHASE_SUSTAINED) MEM_B(NOTE_PHASE, note) = PHASE_RELEASED_SUSTAINED;
    else release_note(rdram, ctx, player, note);
}

static void apply_sustain(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, uint32_t value) {
    const uint32_t phase = MEM_BU(NOTE_PHASE, note);
    if (phase == PHASE_RELEASED) return;
    if (value >= MIDI_CENTER) {
        if (phase == PHASE_ON) MEM_B(NOTE_PHASE, note) = PHASE_SUSTAINED;
    } else if (phase == PHASE_SUSTAINED) {
        MEM_B(NOTE_PHASE, note) = PHASE_ON;
    } else if (phase == PHASE_RELEASED_SUSTAINED) {
        release_note(rdram, ctx, player, note);
    }
}

static void apply_control(uint8_t* rdram, recomp_context* ctx, gpr player, gpr note, uint32_t control, uint32_t value) {
    const gpr voice = ADD32(note, NOTE_VOICE);
    switch (control) {
        case CONTROL_PAN:
            aero_guest_call(rdram, ctx, SET_VOICE_PAN, MEM_W(PLAYER_SYNTHESIZER, player), voice,
                            note_pan(rdram, note, player), 0);
            break;
        case CONTROL_VOLUME:
            if (MEM_BU(NOTE_ENVELOPE_PHASE, note) != ENVELOPE_RELEASE) update_note_volume(rdram, ctx, player, note);
            break;
        case CONTROL_SUSTAIN: apply_sustain(rdram, ctx, player, note, value); break;
        case CONTROL_EFFECT:
            aero_guest_call(rdram, ctx, SET_VOICE_EFFECT, MEM_W(PLAYER_SYNTHESIZER, player), voice, value, 0);
            break;
        default: break;
    }
}

static void change_control(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel, uint32_t control,
                           uint32_t value) {
    int32_t field;
    switch (control) {
        case CONTROL_VOLUME: field = CHANNEL_VOLUME; break;
        case CONTROL_PAN: field = CHANNEL_PAN; break;
        case CONTROL_PRIORITY: field = CHANNEL_PRIORITY; break;
        case CONTROL_SUSTAIN: field = CHANNEL_SUSTAIN; break;
        case CONTROL_EFFECT: field = CHANNEL_EFFECT; break;
        default: return;
    }
    MEM_B(field, channel_state(rdram, player, channel)) = (int8_t)value;
    if (control == CONTROL_PRIORITY) return;
    for (gpr note = MEM_W(PLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
        if (MEM_BU(NOTE_CHANNEL, note) == channel) apply_control(rdram, ctx, player, note, control, value);
    }
}

static void bend_channel(uint8_t* rdram, recomp_context* ctx, gpr player, uint32_t channel, int32_t bend) {
    const int32_t range = MEM_H(CHANNEL_BEND_RANGE, channel_state(rdram, player, channel));
    ctx->r4 = range * bend / MIDI_BEND_CENTER;
    LOOKUP_FUNC(CENTS_TO_RATIO)(rdram, ctx);
    const float ratio = ctx->f0.fl;
    aero_guest_store_f32(rdram, channel_state(rdram, player, channel), CHANNEL_BEND, ratio);
    for (gpr note = MEM_W(PLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
        if (MEM_BU(NOTE_CHANNEL, note) != channel) continue;
        const float pitch = aero_guest_load_f32(rdram, note, NOTE_PITCH) * ratio *
                            aero_guest_load_f32(rdram, note, NOTE_VIBRATO);
        aero_guest_call(rdram, ctx, SET_VOICE_PITCH, MEM_W(PLAYER_SYNTHESIZER, player), ADD32(note, NOTE_VOICE),
                        aero_float_to_word(pitch), 0);
    }
}

static void handle_midi(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    const uint32_t status = MEM_BU(MIDI_STATUS, event);
    const uint32_t first = MEM_BU(MIDI_FIRST, event);
    const uint32_t second = MEM_BU(MIDI_SECOND, event);
    const uint32_t channel = status & 0x0F;
    const gpr caller_stack = aero_guest_enter(ctx, 0xE0);
    switch (status & 0xF0) {
        case 0x90:
            if (second != 0) start_note(rdram, ctx, player, channel, first, second);
            else end_note(rdram, ctx, player, channel, first);
            break;
        case 0x80: end_note(rdram, ctx, player, channel, first); break;
        case 0xA0: {
            const gpr note = find_note(rdram, player, first, channel);
            if (note == 0) break;
            MEM_B(NOTE_VELOCITY, note) = (int8_t)second;
            update_note_volume(rdram, ctx, player, note);
            break;
        }
        case 0xB0: change_control(rdram, ctx, player, channel, first, second); break;
        case 0xC0: {
            const gpr bank = MEM_W(PLAYER_BANK, player);
            if ((int32_t)first >= MEM_H(BANK_COUNT, bank)) break;
            set_channel_instrument(rdram, player, MEM_W(BANK_INSTRUMENTS + first * 4, bank), channel);
            break;
        }
        case 0xD0:
            for (gpr note = MEM_W(PLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
                if (MEM_BU(NOTE_CHANNEL, note) != channel) continue;
                MEM_B(NOTE_VELOCITY, note) = (int8_t)first;
                update_note_volume(rdram, ctx, player, note);
            }
            break;
        case 0xE0:
            bend_channel(rdram, ctx, player, channel, (int32_t)((second << 7) + first) - MIDI_BEND_CENTER);
            break;
        default: break;
    }
    ctx->r29 = caller_stack;
}

void aero_handle_midi_event(uint8_t* rdram, recomp_context* ctx) { handle_midi(rdram, ctx, ctx->r17, ctx->r4); }

static void finish_stopping(uint8_t* rdram, recomp_context* ctx, gpr player) {
    enum { EVENT = 0xBC };
    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_W(PLAYER_STATE, player) = STATE_STOPPING;
    MEM_H(0, event) = EVENT_STOPPED;
    post_event(rdram, ctx, player, event, INT32_MAX);
}

static void read_sequence(uint8_t* rdram, recomp_context* ctx, gpr player) {
    enum { EVENT = 0x88 };
    const gpr sequence = MEM_W(PLAYER_SEQUENCE, player);
    if (sequence == 0) return;
    const gpr event = ADD32(ctx->r29, EVENT);
    aero_guest_call(rdram, ctx, SEQUENCE_READ, sequence, event, 0, 0);
    switch (MEM_H(0, event)) {
        case READ_MIDI:
            handle_midi(rdram, ctx, player, event);
            queue_sequence_event(rdram, ctx, player);
            break;
        case READ_TEMPO:
            change_tempo(rdram, event, player);
            queue_sequence_event(rdram, ctx, player);
            break;
        case READ_END: finish_stopping(rdram, ctx, player); break;
        default: break;
    }
}

static void remove_voice(uint8_t* rdram, recomp_context* ctx, gpr player, gpr voice, gpr note) {
    aero_guest_call(rdram, ctx, STOP_VOICE, MEM_W(PLAYER_SYNTHESIZER, player), voice, 0, 0);
    aero_guest_call(rdram, ctx, FREE_VOICE, MEM_W(PLAYER_SYNTHESIZER, player), voice, 0, 0);
    if (note == 0) note = MEM_W(VOICE_OWNER, voice);
    if (MEM_BU(NOTE_OSCILLATORS, note) != 0) stop_oscillators(rdram, ctx, player, note);
    free_note(rdram, player, voice);
}

static void continue_envelope(uint8_t* rdram, recomp_context* ctx, gpr player) {
    const gpr voice = MEM_W(PLAYER_EVENT + EVENT_TARGET, player);
    const gpr note = MEM_W(VOICE_OWNER, voice);
    if (MEM_BU(NOTE_ENVELOPE_PHASE, note) == ENVELOPE_ATTACK) MEM_B(NOTE_ENVELOPE_PHASE, note) = ENVELOPE_DECAY;
    const int8_t gain = (int8_t)MEM_BU(PLAYER_EVENT + EVENT_EXTRA, player);
    const int32_t decay = MEM_W(PLAYER_EVENT + EVENT_VALUE, player);
    MEM_B(NOTE_ENVELOPE_GAIN, note) = gain;
    MEM_W(NOTE_ENVELOPE_END, note) = (int32_t)((uint32_t)MEM_W(PLAYER_TIME, player) + (uint32_t)decay);
    aero_guest_call(rdram, ctx, SET_VOICE_VOLUME, MEM_W(PLAYER_SYNTHESIZER, player), voice,
                    note_volume(rdram, note, player), decay);
}

static void update_oscillator(uint8_t* rdram, recomp_context* ctx, gpr player, int16_t type) {
    enum { VALUE = 0xA8, EVENT = 0xBC };
    const gpr note = MEM_W(PLAYER_EVENT + EVENT_TARGET, player);
    const gpr oscillator = MEM_W(PLAYER_EVENT + EVENT_VALUE, player);
    const uint32_t channel = MEM_BU(PLAYER_EVENT + EVENT_EXTRA, player);
    const gpr value = ADD32(ctx->r29, VALUE);
    const int32_t delay = (int32_t)aero_guest_result(rdram, ctx, MEM_W(PLAYER_UPDATE_OSCILLATOR, player), oscillator, value, 0, 0);
    if (type == EVENT_TREMOLO) {
        MEM_B(NOTE_TREMOLO, note) = (int8_t)aero_float_to_u32(aero_guest_load_f32(rdram, value, 0));
        update_note_volume(rdram, ctx, player, note);
    } else {
        MEM_W(NOTE_VIBRATO, note) = MEM_W(0, value);
        const float pitch = aero_guest_load_f32(rdram, note, NOTE_PITCH) * aero_guest_load_f32(rdram, note, NOTE_VIBRATO);
        const float bend = aero_guest_load_f32(rdram, channel_state(rdram, player, channel), CHANNEL_BEND);
        aero_guest_call(rdram, ctx, SET_VOICE_PITCH, MEM_W(PLAYER_SYNTHESIZER, player), ADD32(note, NOTE_VOICE),
                        aero_float_to_word(bend * pitch), 0);
    }
    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_H(0, event) = type;
    MEM_W(EVENT_TARGET, event) = (int32_t)note;
    MEM_W(EVENT_VALUE, event) = (int32_t)oscillator;
    if (type == EVENT_VIBRATO) MEM_B(EVENT_EXTRA, event) = (int8_t)channel;
    post_event(rdram, ctx, player, event, delay);
}

static void stop_playing(uint8_t* rdram, recomp_context* ctx, gpr player) {
    if (MEM_W(PLAYER_STATE, player) != STATE_PLAYING) return;
    const gpr events = ADD32(player, PLAYER_EVENTS);
    aero_guest_call(rdram, ctx, REMOVE_AUDIO_EVENTS, events, EVENT_SEQUENCE, 0, 0);
    aero_guest_call(rdram, ctx, REMOVE_AUDIO_EVENTS, events, EVENT_MIDI, 0, 0);
    for (gpr note = MEM_W(PLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
        const gpr voice = ADD32(note, NOTE_VOICE);
        if (voice_needs_release(rdram, player, voice, STOP_FADE_MICROSECONDS)) {
            release_voice(rdram, ctx, player, voice, STOP_FADE_MICROSECONDS);
        }
    }
    finish_stopping(rdram, ctx, player);
}

static void silence_player(uint8_t* rdram, recomp_context* ctx, gpr player) {
    if (MEM_W(PLAYER_STATE, player) != STATE_STOPPING) return;
    gpr note;
    while ((note = MEM_W(PLAYER_FIRST_NOTE, player)) != 0) {
        remove_voice(rdram, ctx, player, ADD32(note, NOTE_VOICE), note);
    }
    MEM_W(PLAYER_TIME, player) = 0;
    MEM_W(PLAYER_STATE, player) = STATE_STOPPED;
}

static void handle_player_event(uint8_t* rdram, recomp_context* ctx, gpr player) {
    enum { FRAME_EVENT = 0xBC };
    const gpr event = ADD32(player, PLAYER_EVENT);
    const uint32_t type = MEM_HU(0, event);
    switch (type) {
        case EVENT_SEQUENCE: read_sequence(rdram, ctx, player); break;
        case EVENT_MIDI: handle_midi(rdram, ctx, player, event); break;
        case EVENT_NOTE_END: remove_voice(rdram, ctx, player, MEM_W(EVENT_TARGET, event), 0); break;
        case EVENT_ENVELOPE: continue_envelope(rdram, ctx, player); break;
        case EVENT_TEMPO: change_tempo(rdram, event, player); break;
        case EVENT_FRAME: {
            const gpr frame = ADD32(ctx->r29, FRAME_EVENT);
            MEM_H(0, frame) = EVENT_FRAME;
            post_event(rdram, ctx, player, frame, MEM_W(PLAYER_FRAME_TIME, player));
            break;
        }
        case EVENT_VOLUME:
            MEM_H(PLAYER_VOLUME, player) = MEM_H(EVENT_TARGET, event);
            for (gpr note = MEM_W(PLAYER_FIRST_NOTE, player); note != 0; note = MEM_W(NOTE_NEXT, note)) {
                update_note_volume(rdram, ctx, player, note);
            }
            break;
        case EVENT_LOOP:
            MEM_W(PLAYER_LOOP_START, player) = MEM_W(EVENT_TARGET, event);
            MEM_W(PLAYER_LOOP_END, player) = MEM_W(EVENT_VALUE, event);
            MEM_W(PLAYER_LOOP_COUNT, player) = MEM_W(EVENT_EXTRA, event);
            break;
        case EVENT_PRIORITY:
            MEM_B(CHANNEL_PRIORITY, channel_state(rdram, player, MEM_BU(EVENT_TARGET, event))) =
                (int8_t)MEM_BU(EVENT_TARGET + 1, event);
            break;
        case EVENT_SET_SEQUENCE: {
            const gpr sequence = MEM_W(EVENT_TARGET, event);
            MEM_W(PLAYER_SEQUENCE, player) = (int32_t)sequence;
            set_tick_length(rdram, player, sequence, 500000.0f);
            if (MEM_W(PLAYER_BANK, player) != 0) load_bank(rdram, player, MEM_W(PLAYER_BANK, player));
            break;
        }
        case EVENT_SET_BANK:
            MEM_W(PLAYER_BANK, player) = MEM_W(EVENT_TARGET, event);
            load_bank(rdram, player, MEM_W(PLAYER_BANK, player));
            break;
        case EVENT_PLAY:
            if (MEM_W(PLAYER_STATE, player) == STATE_PLAYING) break;
            MEM_W(PLAYER_STATE, player) = STATE_PLAYING;
            queue_sequence_event(rdram, ctx, player);
            break;
        case EVENT_STOPPED: silence_player(rdram, ctx, player); break;
        case EVENT_STOP: stop_playing(rdram, ctx, player); break;
        case EVENT_TREMOLO:
        case EVENT_VIBRATO: update_oscillator(rdram, ctx, player, (int16_t)type); break;
        default: break;
    }
}

void aero_run_sequence_player(uint8_t* rdram, recomp_context* ctx) {
    const gpr player = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0xD0);
    const gpr current = ADD32(player, PLAYER_EVENT);
    int32_t delta;
    do {
        handle_player_event(rdram, ctx, player);
        delta = (int32_t)aero_guest_result(rdram, ctx, TAKE_AUDIO_EVENT, ADD32(player, PLAYER_EVENTS),
                                           current, 0, 0);
        delta = aero_audio_restore_frame_event(rdram, current, EVENT_FRAME, ADD32(player, PLAYER_FRAME_TIME), delta);
        MEM_W(PLAYER_NEXT_DELTA, player) = delta;
    } while (delta == 0);
    MEM_W(PLAYER_TIME, player) = (int32_t)((uint32_t)MEM_W(PLAYER_TIME, player) + (uint32_t)delta);
    ctx->r2 = delta;
    ctx->r29 = caller_stack;
}

static void link_free_notes(uint8_t* rdram, gpr player, gpr config, gpr notes) {
    enum { NOTE_SIZE = 0x38 };
    MEM_W(PLAYER_FREE_NOTES, player) = 0;
    gpr note = notes;
    for (int32_t i = 0; i < MEM_W(CONFIG_NOTE_COUNT, config); ++i) {
        MEM_W(NOTE_NEXT, note) = MEM_W(PLAYER_FREE_NOTES, player);
        MEM_W(PLAYER_FREE_NOTES, player) = (int32_t)note;
        note = ADD32(note, NOTE_SIZE);
    }
    MEM_W(PLAYER_FIRST_NOTE, player) = 0;
    MEM_W(PLAYER_LAST_NOTE, player) = 0;
}

static gpr allocate_player_memory(uint8_t* rdram, recomp_context* ctx, gpr heap, gpr count, int32_t size) {
    MEM_W(0x10, ctx->r29) = size;
    return aero_guest_result(rdram, ctx, ALLOCATE_AUDIO, 0, 0, heap, count);
}

void aero_init_track_player(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40, NOTE_SIZE = 0x38, EVENT_SIZE = 0x1C };
    enum { DEFAULT_TICK_MICROSECONDS = 488, DEFAULT_FRAME_MICROSECONDS = 16000, FULL_VOLUME = 0x7FFF };
    enum { ALL_CHANNELS = 0xFF, FRAME_EVENT = 9 };
    const gpr player = ctx->r4;
    const gpr config = ctx->r5;
    const gpr heap = MEM_W(CONFIG_HEAP, config);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    MEM_W(PLAYER_BANK, player) = 0;
    MEM_W(PLAYER_SEQUENCE, player) = 0;
    MEM_H(PLAYER_CHANNEL_MASK, player) = ALL_CHANNELS;
    MEM_W(PLAYER_TICK_MICROSECONDS, player) = DEFAULT_TICK_MICROSECONDS;
    MEM_W(PLAYER_NEXT_DELTA, player) = 0;
    MEM_W(PLAYER_STATE, player) = 0;
    MEM_H(PLAYER_VOLUME, player) = FULL_VOLUME;
    MEM_W(PLAYER_SYNTHESIZER, player) = MEM_W(0, SYNTHESIZER);
    MEM_W(PLAYER_FRAME_TIME, player) = DEFAULT_FRAME_MICROSECONDS;
    MEM_W(PLAYER_TIME, player) = 0;
    MEM_B(PLAYER_OSCILLATOR_FLAGS, player) = MEM_B(CONFIG_OSCILLATOR_FLAGS, config);
    MEM_W(PLAYER_START_OSCILLATOR, player) = MEM_W(CONFIG_START_OSCILLATOR, config);
    MEM_W(PLAYER_UPDATE_OSCILLATOR, player) = MEM_W(CONFIG_UPDATE_OSCILLATOR, config);
    MEM_W(PLAYER_STOP_OSCILLATOR, player) = MEM_W(CONFIG_STOP_OSCILLATOR, config);
    MEM_W(PLAYER_LOOP_START, player) = 0;
    MEM_W(PLAYER_LOOP_END, player) = 0;
    MEM_W(PLAYER_LOOP_COUNT, player) = 0;
    MEM_H(PLAYER_EVENT, player) = FRAME_EVENT;
    MEM_B(PLAYER_CHANNEL_COUNT, player) = MEM_B(CONFIG_CHANNEL_COUNT, config);
    const gpr channels = MEM_BU(CONFIG_CHANNEL_COUNT, config);
    MEM_W(PLAYER_CHANNELS, player) =
        (int32_t)allocate_player_memory(rdram, ctx, heap, channels, CHANNEL_SIZE);
    ctx->r4 = player;
    aero_clear_channels(rdram, ctx);
    const gpr notes = allocate_player_memory(rdram, ctx, heap, MEM_W(CONFIG_NOTE_COUNT, config), NOTE_SIZE);
    link_free_notes(rdram, player, config, notes);
    const gpr events = allocate_player_memory(rdram, ctx, heap, MEM_W(CONFIG_EVENT_COUNT, config), EVENT_SIZE);
    aero_guest_call(rdram, ctx, INIT_AUDIO_EVENTS, ADD32(player, PLAYER_EVENTS), events,
                    MEM_W(CONFIG_EVENT_COUNT, config), 0);
    MEM_W(PLAYER_NEXT, player) = 0;
    MEM_W(PLAYER_HANDLER, player) = (int32_t)RUN_SEQUENCE_PLAYER;
    MEM_W(PLAYER_CLIENT, player) = (int32_t)player;
    aero_guest_call(rdram, ctx, ADD_SYNTH_PLAYER, MEM_W(0, SYNTHESIZER), player, 0, 0);
    ctx->r29 = caller_stack;
}

#include "aero_guest_math.h"
#include "aero_guest_sdk.h"

#define POST_AUDIO_EVENT AERO_ADDR(0x8006A27Cu, 0x8006AD0Cu)

enum {
    TRACK_COUNT = 16,
    FILE_DIVISION = 0x40,

    SEQ_FILE = 0x00,
    SEQ_TRACKS = 0x04,
    SEQ_BEATS_PER_TICK = 0x08,
    SEQ_TICKS = 0x0C,
    SEQ_LAST_DELTA = 0x10,
    SEQ_DELTA_PENDING = 0x14,
    SEQ_CURSOR = 0x18,
    SEQ_REPEAT_CURSOR = 0x58,
    SEQ_REPEAT_LENGTH = 0x98,
    SEQ_STATUS = 0xA8,
    SEQ_TRACK_DELTA = 0xB8,

    EVENT_TYPE = 0x00,
    EVENT_DELTA = 0x04,
    EVENT_STATUS = 0x08,
    EVENT_FIRST_BYTE = 0x09,
    EVENT_SECOND_BYTE = 0x0A,
    EVENT_TEMPO = 0x0B,
    EVENT_DURATION = 0x0C,

    REPEAT_MARKER = 0xFE,
    META_STATUS = 0xFF,
    META_LOOP_END = 0x2D,
    META_LOOP_START = 0x2E,
    META_TRACK_END = 0x2F,
    META_TEMPO = 0x51,
    LOOP_FOREVER = 0xFF,

    MIDI_NOTE_ON = 0x90,
    MIDI_PROGRAM = 0xC0,
    MIDI_CHANNEL_PRESSURE = 0xD0,

    READ_MIDI = 1,
    READ_TEMPO = 3,
    READ_SEQUENCE_END = 4,
    READ_TRACK_END = 18,
    READ_LOOP_START = 19,
    READ_LOOP_END = 20,

    PLAYER_EVENTS = 0x48,
    PLAYER_SET_VOLUME = 10,
    PLAYER_SET_SEQUENCE = 13,
    PLAYER_PLAY = 15,
    PLAYER_STOP = 17,
};

static uint32_t take_byte(uint8_t* rdram, gpr sequence, int32_t cursor_offset) {
    const gpr cursor = MEM_W(cursor_offset, sequence);
    MEM_W(cursor_offset, sequence) = (int32_t)ADD32(cursor, 1);
    return MEM_BU(0, cursor);
}

static uint32_t take_repeated_byte(uint8_t* rdram, gpr sequence, uint32_t track) {
    const gpr length = ADD32(sequence, SEQ_REPEAT_LENGTH + track);
    const uint32_t value = take_byte(rdram, sequence, (int32_t)(SEQ_REPEAT_CURSOR + track * 4));
    MEM_B(0, length) = (int8_t)(MEM_BU(0, length) - 1);
    return value;
}

static uint32_t read_track_byte(uint8_t* rdram, gpr sequence, uint32_t track) {
    if (MEM_BU(SEQ_REPEAT_LENGTH + track, sequence) != 0) return take_repeated_byte(rdram, sequence, track);
    const int32_t cursor = (int32_t)(SEQ_CURSOR + track * 4);
    const uint32_t value = take_byte(rdram, sequence, cursor);
    if (value != REPEAT_MARKER) return value;
    const uint32_t high = take_byte(rdram, sequence, cursor);
    if (high == REPEAT_MARKER) return value;
    const uint32_t low = take_byte(rdram, sequence, cursor);
    const uint32_t length = take_byte(rdram, sequence, cursor);
    const uint32_t distance = (high << 8) + low + 4;
    MEM_W(SEQ_REPEAT_CURSOR + track * 4, sequence) = (int32_t)((uint32_t)MEM_W(cursor, sequence) - distance);
    MEM_B(SEQ_REPEAT_LENGTH + track, sequence) = (int8_t)length;
    return take_repeated_byte(rdram, sequence, track);
}

static uint32_t read_track_number(uint8_t* rdram, gpr sequence, uint32_t track) {
    uint32_t byte = read_track_byte(rdram, sequence, track);
    uint32_t value = byte & 0x7F;
    while ((byte & 0x80) != 0) {
        byte = read_track_byte(rdram, sequence, track);
        value = (value << 7) + (byte & 0x7F);
    }
    return value;
}

void aero_read_sequence_byte(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = read_track_byte(rdram, ctx->r4, (uint32_t)ctx->r5);
}

void aero_read_sequence_number(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = (gpr)(int32_t)read_track_number(rdram, ctx->r10, (uint32_t)ctx->r11);
}

static uint32_t next_track(uint8_t* rdram, gpr sequence, uint32_t* track) {
    uint32_t nearest = UINT32_MAX;
    for (uint32_t i = 0; i < TRACK_COUNT; ++i) {
        if (((uint32_t)MEM_W(SEQ_TRACKS, sequence) >> i & 1) == 0) continue;
        const gpr delta = ADD32(sequence, SEQ_TRACK_DELTA + i * 4);
        if (MEM_W(SEQ_DELTA_PENDING, sequence) != 0) {
            MEM_W(0, delta) = (int32_t)((uint32_t)MEM_W(0, delta) - (uint32_t)MEM_W(SEQ_LAST_DELTA, sequence));
        }
        if ((uint32_t)MEM_W(0, delta) < nearest) {
            nearest = (uint32_t)MEM_W(0, delta);
            *track = i;
        }
    }
    return nearest;
}

static void read_loop_end(uint8_t* rdram, gpr sequence, uint32_t track) {
    const gpr cursor = MEM_W(SEQ_CURSOR + track * 4, sequence);
    gpr target = ADD32(cursor, 6);
    const uint32_t remaining = MEM_BU(1, cursor);
    if (remaining == 0) {
        MEM_B(1, cursor) = (int8_t)MEM_BU(0, cursor);
    } else {
        if (remaining != LOOP_FOREVER) MEM_B(1, cursor) = (int8_t)(remaining - 1);
        const uint32_t distance = (uint32_t)MEM_BU(2, cursor) << 24 | (uint32_t)MEM_BU(3, cursor) << 16 |
                                  (uint32_t)MEM_BU(4, cursor) << 8 | MEM_BU(5, cursor);
        target = SUB32(target, distance);
    }
    MEM_W(SEQ_CURSOR + track * 4, sequence) = (int32_t)target;
}

static void read_meta_event(uint8_t* rdram, gpr sequence, uint32_t track, gpr event) {
    const uint32_t type = read_track_byte(rdram, sequence, track);
    switch (type) {
        case META_TEMPO:
            MEM_H(EVENT_TYPE, event) = READ_TEMPO;
            MEM_B(EVENT_STATUS, event) = (int8_t)META_STATUS;
            MEM_B(EVENT_FIRST_BYTE, event) = META_TEMPO;
            for (int i = 0; i < 3; ++i) MEM_B(EVENT_TEMPO + i, event) = (int8_t)read_track_byte(rdram, sequence, track);
            break;
        case META_TRACK_END: {
            const uint32_t tracks = (uint32_t)MEM_W(SEQ_TRACKS, sequence) ^ 1u << track;
            MEM_W(SEQ_TRACKS, sequence) = (int32_t)tracks;
            MEM_H(EVENT_TYPE, event) = tracks != 0 ? READ_TRACK_END : READ_SEQUENCE_END;
            return;
        }
        case META_LOOP_START:
            read_track_byte(rdram, sequence, track);
            read_track_byte(rdram, sequence, track);
            MEM_H(EVENT_TYPE, event) = READ_LOOP_START;
            break;
        case META_LOOP_END:
            read_loop_end(rdram, sequence, track);
            MEM_H(EVENT_TYPE, event) = READ_LOOP_END;
            break;
        default: return;
    }
    MEM_B(SEQ_STATUS + track, sequence) = 0;
}

static void read_midi_event(uint8_t* rdram, gpr sequence, uint32_t track, uint32_t first, gpr event) {
    MEM_H(EVENT_TYPE, event) = READ_MIDI;
    uint32_t status = MEM_BU(SEQ_STATUS + track, sequence);
    uint32_t value = first;
    if ((first & 0x80) != 0) {
        status = first;
        value = read_track_byte(rdram, sequence, track);
        MEM_B(SEQ_STATUS + track, sequence) = (int8_t)status;
    }
    MEM_B(EVENT_STATUS, event) = (int8_t)status;
    MEM_B(EVENT_FIRST_BYTE, event) = (int8_t)value;
    const uint32_t message = status & 0xF0;
    if (message == MIDI_PROGRAM || message == MIDI_CHANNEL_PRESSURE) {
        MEM_B(EVENT_SECOND_BYTE, event) = 0;
        return;
    }
    MEM_B(EVENT_SECOND_BYTE, event) = (int8_t)read_track_byte(rdram, sequence, track);
    if (message == MIDI_NOTE_ON) MEM_W(EVENT_DURATION, event) = (int32_t)read_track_number(rdram, sequence, track);
}

void aero_read_sequence_event(uint8_t* rdram, recomp_context* ctx) {
    const gpr sequence = ctx->r4;
    const gpr event = ctx->r5;
    uint32_t track = 0;
    const uint32_t delta = next_track(rdram, sequence, &track);
    const uint32_t first = read_track_byte(rdram, sequence, track);
    if (first == META_STATUS) read_meta_event(rdram, sequence, track, event);
    else read_midi_event(rdram, sequence, track, first, event);

    MEM_W(EVENT_DELTA, event) = (int32_t)delta;
    MEM_W(SEQ_LAST_DELTA, sequence) = (int32_t)delta;
    MEM_W(SEQ_TICKS, sequence) = (int32_t)((uint32_t)MEM_W(SEQ_TICKS, sequence) + delta);
    if (MEM_H(EVENT_TYPE, event) != READ_TRACK_END) {
        const uint32_t wait = read_track_number(rdram, sequence, track);
        const gpr track_delta = ADD32(sequence, SEQ_TRACK_DELTA + track * 4);
        MEM_W(0, track_delta) = (int32_t)((uint32_t)MEM_W(0, track_delta) + wait);
    }
    MEM_W(SEQ_DELTA_PENDING, sequence) = 1;
}

void aero_open_sequence(uint8_t* rdram, recomp_context* ctx) {
    const gpr sequence = ctx->r4;
    const gpr file = ctx->r5;
    MEM_W(SEQ_FILE, sequence) = (int32_t)file;
    MEM_W(SEQ_TRACKS, sequence) = 0;
    MEM_W(SEQ_LAST_DELTA, sequence) = 0;
    MEM_W(SEQ_TICKS, sequence) = 0;
    MEM_W(SEQ_DELTA_PENDING, sequence) = 1;
    for (uint32_t track = 0; track < TRACK_COUNT; ++track) {
        MEM_B(SEQ_STATUS + track, sequence) = 0;
        MEM_W(SEQ_REPEAT_CURSOR + track * 4, sequence) = 0;
        MEM_B(SEQ_REPEAT_LENGTH + track, sequence) = 0;
        const gpr offsets = MEM_W(SEQ_FILE, sequence);
        const int32_t offset = MEM_W(track * 4, offsets);
        if (offset == 0) {
            MEM_W(SEQ_CURSOR + track * 4, sequence) = 0;
            continue;
        }
        MEM_W(SEQ_TRACKS, sequence) = MEM_W(SEQ_TRACKS, sequence) | 1 << track;
        MEM_W(SEQ_CURSOR + track * 4, sequence) = (int32_t)ADD32(file, offset);
        MEM_W(SEQ_TRACK_DELTA + track * 4, sequence) = (int32_t)read_track_number(rdram, sequence, track);
    }
    const float division = aero_u32_to_float((uint32_t)MEM_W(FILE_DIVISION, MEM_W(SEQ_FILE, sequence)));
    aero_guest_store_f32(rdram, sequence, SEQ_BEATS_PER_TICK, (float)(1.0 / (double)division));
}

void aero_next_sequence_delta(uint8_t* rdram, recomp_context* ctx) {
    const gpr sequence = ctx->r4;
    const gpr result = ctx->r5;
    ctx->r2 = 0;
    if (MEM_W(SEQ_TRACKS, sequence) == 0) return;
    uint32_t track = 0;
    const uint32_t delta = next_track(rdram, sequence, &track);
    MEM_W(SEQ_DELTA_PENDING, sequence) = 0;
    MEM_W(0, result) = (int32_t)delta;
    ctx->r2 = 1;
}

static gpr begin_player_event(uint8_t* rdram, recomp_context* ctx, int16_t type) {
    enum { FRAME = 0x28, EVENT = 0x18 };
    ctx->r29 = ADD32(ctx->r29, -FRAME);
    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_H(0, event) = type;
    return event;
}

static void post_player_event(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    aero_guest_call(rdram, ctx, POST_AUDIO_EVENT, ADD32(player, PLAYER_EVENTS), event, 0, 0);
}

void aero_set_player_volume(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = ctx->r29;
    const int16_t volume = (int16_t)ctx->r5;
    const gpr event = begin_player_event(rdram, ctx, PLAYER_SET_VOLUME);
    MEM_H(4, event) = volume;
    post_player_event(rdram, ctx, ctx->r4, event);
    ctx->r29 = caller_stack;
}

void aero_set_player_sequence(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = ctx->r29;
    const gpr sequence = ctx->r5;
    const gpr event = begin_player_event(rdram, ctx, PLAYER_SET_SEQUENCE);
    MEM_W(4, event) = (int32_t)sequence;
    post_player_event(rdram, ctx, ctx->r4, event);
    ctx->r29 = caller_stack;
}

void aero_play_sequence(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = ctx->r29;
    post_player_event(rdram, ctx, ctx->r4, begin_player_event(rdram, ctx, PLAYER_PLAY));
    ctx->r29 = caller_stack;
}

void aero_stop_sequence(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = ctx->r29;
    post_player_event(rdram, ctx, ctx->r4, begin_player_event(rdram, ctx, PLAYER_STOP));
    ctx->r29 = caller_stack;
}

void aero_cents_to_ratio(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    int32_t cents = (int32_t)ctx->r4;
    float power = cents >= 0 ? 1.00057781f : 0.99942255f;
    if (cents < 0) cents = (int32_t)(0u - (uint32_t)cents);
    float ratio = 1.0f;
    while (cents != 0) {
        if ((cents & 1) != 0) ratio *= power;
        power *= power;
        cents >>= 1;
    }
    ctx->f0.fl = ratio;
}

enum {
    MARKER_TRACKS = 0x00,
    MARKER_TICKS = 0x04,
    MARKER_LAST_DELTA = 0x08,
    MARKER_CURSOR = 0x0C,
    MARKER_REPEAT_CURSOR = 0x4C,
    MARKER_REPEAT_LENGTH = 0x8C,
    MARKER_STATUS = 0x9C,
    MARKER_TRACK_DELTA = 0xAC,
};

static void save_sequence_marker(uint8_t* rdram, gpr sequence, gpr marker) {
    MEM_W(MARKER_TRACKS, marker) = MEM_W(SEQ_TRACKS, sequence);
    MEM_W(MARKER_TICKS, marker) = MEM_W(SEQ_TICKS, sequence);
    MEM_W(MARKER_LAST_DELTA, marker) = MEM_W(SEQ_LAST_DELTA, sequence);
    for (uint32_t track = 0; track < TRACK_COUNT; ++track) {
        const uint32_t word = track * 4;
        MEM_W(MARKER_CURSOR + word, marker) = MEM_W(SEQ_CURSOR + word, sequence);
        MEM_W(MARKER_REPEAT_CURSOR + word, marker) = MEM_W(SEQ_REPEAT_CURSOR + word, sequence);
        MEM_B(MARKER_REPEAT_LENGTH + track, marker) = MEM_B(SEQ_REPEAT_LENGTH + track, sequence);
        MEM_B(MARKER_STATUS + track, marker) = MEM_B(SEQ_STATUS + track, sequence);
        MEM_W(MARKER_TRACK_DELTA + word, marker) = MEM_W(SEQ_TRACK_DELTA + word, sequence);
    }
}

void aero_save_sequence_marker(uint8_t* rdram, recomp_context* ctx) { save_sequence_marker(rdram, ctx->r4, ctx->r5); }

void aero_restore_sequence_marker(uint8_t* rdram, recomp_context* ctx) {
    const gpr sequence = ctx->r4;
    const gpr marker = ctx->r5;
    MEM_W(SEQ_TRACKS, sequence) = MEM_W(MARKER_TRACKS, marker);
    MEM_W(SEQ_TICKS, sequence) = MEM_W(MARKER_TICKS, marker);
    MEM_W(SEQ_LAST_DELTA, sequence) = MEM_W(MARKER_LAST_DELTA, marker);
    for (uint32_t track = 0; track < TRACK_COUNT; ++track) {
        const uint32_t word = track * 4;
        MEM_W(SEQ_CURSOR + word, sequence) = MEM_W(MARKER_CURSOR + word, marker);
        MEM_W(SEQ_REPEAT_CURSOR + word, sequence) = MEM_W(MARKER_REPEAT_CURSOR + word, marker);
        MEM_B(SEQ_REPEAT_LENGTH + track, sequence) = MEM_B(MARKER_REPEAT_LENGTH + track, marker);
        MEM_B(SEQ_STATUS + track, sequence) = MEM_B(MARKER_STATUS + track, marker);
        MEM_W(SEQ_TRACK_DELTA + word, sequence) = MEM_W(MARKER_TRACK_DELTA + word, marker);
    }
}

void aero_mark_sequence_ticks(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x150, SCRATCH_SEQUENCE = 0x48, EVENT = 0x140 };
    const gpr marker = ctx->r5;
    const uint32_t wanted = (uint32_t)ctx->r6;
    const gpr file = MEM_W(SEQ_FILE, ctx->r4);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr sequence = ADD32(ctx->r29, SCRATCH_SEQUENCE);
    const gpr event = ADD32(ctx->r29, EVENT);
    ctx->r4 = sequence;
    ctx->r5 = file;
    aero_open_sequence(rdram, ctx);
    do {
        save_sequence_marker(rdram, sequence, marker);
        ctx->r4 = sequence;
        ctx->r5 = event;
        aero_read_sequence_event(rdram, ctx);
    } while (MEM_H(EVENT_TYPE, event) != READ_SEQUENCE_END && (uint32_t)MEM_W(SEQ_TICKS, sequence) < wanted);
    ctx->r29 = caller_stack;
}

void aero_get_sequence_ticks(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = MEM_W(SEQ_TICKS, ctx->r4); }

static double file_division(uint8_t* rdram, gpr sequence) {
    return (double)(uint32_t)MEM_W(FILE_DIVISION, MEM_W(SEQ_FILE, sequence));
}

void aero_seconds_to_track_ticks(uint8_t* rdram, recomp_context* ctx) {
    const double microseconds = (double)aero_word_to_float(ctx->r5) * 1000000.0;
    const double scaled = microseconds * file_division(rdram, ctx->r4);
    ctx->r2 = S32(aero_double_to_u32(scaled / (double)(uint32_t)ctx->r6));
}

void aero_track_ticks_to_seconds(uint8_t* rdram, recomp_context* ctx) {
    const float elapsed = (float)(int32_t)ctx->r5 * aero_u32_to_float((uint32_t)ctx->r6);
    const uint32_t division = (uint32_t)MEM_W(FILE_DIVISION, MEM_W(SEQ_FILE, ctx->r4));
    ctx->f0.fl = (float)((double)elapsed / ((double)aero_u32_to_float(division) * 1000000.0));
}

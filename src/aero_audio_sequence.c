#include "aero_libaudio.h"

enum {
    FILE_DIVISION = 0x40,

    REPEAT_MARKER = 0xFE,
    META_LOOP_END = 0x2D,
    META_LOOP_START = 0x2E,
    LOOP_FOREVER = 0xFF,
    TEMPO_BYTES = 3,

    LOOP_END_COUNT = 0,
    LOOP_END_REMAINING = 1,
    LOOP_END_DISTANCE_TOP = 2,
    LOOP_END_DISTANCE_UPPER = 3,
    LOOP_END_DISTANCE_LOWER = 4,
    LOOP_END_DISTANCE_BOTTOM = 5,
    LOOP_END_SIZE = 6,

    REPEAT_COMMAND_SIZE = 4,
    CURSOR_BYTES = 4,
    TICK_BYTES = 4,
};

static uint32_t take_byte(uint8_t* rdram, gpr sequence, int32_t cursor_offset) {
    const gpr cursor = MEM_W(cursor_offset, sequence);
    MEM_W(cursor_offset, sequence) = (int32_t)ADD32(cursor, sizeof(uint8_t));
    return POINTEE_BU(cursor);
}

static uint32_t take_repeated_byte(uint8_t* rdram, gpr sequence, uint32_t track) {
    const gpr length = ADD32(sequence, COMPRESSED_SEQUENCE_REPEAT_LENGTHS + track);
    const uint32_t value =
        take_byte(rdram, sequence, (int32_t)(COMPRESSED_SEQUENCE_REPEAT_CURSORS + track * CURSOR_BYTES));
    POINTEE_B(length) = (int8_t)(POINTEE_BU(length) - 1);
    return value;
}

static uint32_t read_track_byte(uint8_t* rdram, gpr sequence, uint32_t track) {
    if (MEM_BU(COMPRESSED_SEQUENCE_REPEAT_LENGTHS + track, sequence) != 0)
        return take_repeated_byte(rdram, sequence, track);
    const int32_t cursor = (int32_t)(COMPRESSED_SEQUENCE_CURSORS + track * CURSOR_BYTES);
    const uint32_t value = take_byte(rdram, sequence, cursor);
    if (value != REPEAT_MARKER) return value;
    const uint32_t high = take_byte(rdram, sequence, cursor);
    if (high == REPEAT_MARKER) return value;
    const uint32_t low = take_byte(rdram, sequence, cursor);
    const uint32_t length = take_byte(rdram, sequence, cursor);
    const uint32_t distance = (high << 8) + low + REPEAT_COMMAND_SIZE;
    MEM_W(COMPRESSED_SEQUENCE_REPEAT_CURSORS + track * CURSOR_BYTES, sequence) =
        (int32_t)((uint32_t)MEM_W(cursor, sequence) - distance);
    MEM_B(COMPRESSED_SEQUENCE_REPEAT_LENGTHS + track, sequence) = (int8_t)length;
    return take_repeated_byte(rdram, sequence, track);
}

static uint32_t read_track_number(uint8_t* rdram, gpr sequence, uint32_t track) {
    uint32_t byte = read_track_byte(rdram, sequence, track);
    uint32_t value = byte & MIDI_NUMBER_MASK;
    while ((byte & MIDI_NUMBER_CONTINUES) != 0) {
        byte = read_track_byte(rdram, sequence, track);
        value = (value << MIDI_NUMBER_BITS) + (byte & MIDI_NUMBER_MASK);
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
    for (uint32_t i = 0; i < COMPRESSED_SEQUENCE_TRACK_COUNT; ++i) {
        if (((uint32_t)MEM_W(COMPRESSED_SEQUENCE_TRACKS, sequence) >> i & 1) == 0) continue;
        const gpr delta = ADD32(sequence, COMPRESSED_SEQUENCE_TRACK_DELTAS + i * TICK_BYTES);
        if (MEM_W(COMPRESSED_SEQUENCE_DELTA_PENDING, sequence) != 0) {
            POINTEE_W(delta) =
                (int32_t)((uint32_t)POINTEE_W(delta) - (uint32_t)MEM_W(COMPRESSED_SEQUENCE_LAST_DELTA, sequence));
        }
        if ((uint32_t)POINTEE_W(delta) < nearest) {
            nearest = (uint32_t)POINTEE_W(delta);
            *track = i;
        }
    }
    return nearest;
}

static void read_loop_end(uint8_t* rdram, gpr sequence, uint32_t track) {
    const gpr cursor = MEM_W(COMPRESSED_SEQUENCE_CURSORS + track * CURSOR_BYTES, sequence);
    gpr target = ADD32(cursor, LOOP_END_SIZE);
    const uint32_t remaining = MEM_BU(LOOP_END_REMAINING, cursor);
    if (remaining == 0) {
        MEM_B(LOOP_END_REMAINING, cursor) = (int8_t)MEM_BU(LOOP_END_COUNT, cursor);
    } else {
        if (remaining != LOOP_FOREVER) MEM_B(LOOP_END_REMAINING, cursor) = (int8_t)(remaining - 1);
        const uint32_t distance = (uint32_t)MEM_BU(LOOP_END_DISTANCE_TOP, cursor) << 24 |
                                  (uint32_t)MEM_BU(LOOP_END_DISTANCE_UPPER, cursor) << 16 |
                                  (uint32_t)MEM_BU(LOOP_END_DISTANCE_LOWER, cursor) << 8 |
                                  MEM_BU(LOOP_END_DISTANCE_BOTTOM, cursor);
        target = SUB32(target, distance);
    }
    MEM_W(COMPRESSED_SEQUENCE_CURSORS + track * CURSOR_BYTES, sequence) = (int32_t)target;
}

static void read_meta_event(uint8_t* rdram, gpr sequence, uint32_t track, gpr event) {
    const uint32_t type = read_track_byte(rdram, sequence, track);
    switch (type) {
        case MIDI_META_TEMPO:
            MEM_H(EVENT_TYPE, event) = EVENT_TEMPO;
            MEM_B(MIDI_EVENT_STATUS, event) = (int8_t)MIDI_META;
            MEM_B(TEMPO_EVENT_META_TYPE, event) = MIDI_META_TEMPO;
            for (int i = 0; i < TEMPO_BYTES; ++i)
                MEM_B(TEMPO_EVENT_HIGH_BYTE + i, event) = (int8_t)read_track_byte(rdram, sequence, track);
            break;
        case MIDI_META_TRACK_END: {
            const uint32_t tracks = (uint32_t)MEM_W(COMPRESSED_SEQUENCE_TRACKS, sequence) ^ 1u << track;
            MEM_W(COMPRESSED_SEQUENCE_TRACKS, sequence) = (int32_t)tracks;
            MEM_H(EVENT_TYPE, event) = tracks != 0 ? EVENT_TRACK_END : EVENT_SEQUENCE_END;
            return;
        }
        case META_LOOP_START:
            read_track_byte(rdram, sequence, track);
            read_track_byte(rdram, sequence, track);
            MEM_H(EVENT_TYPE, event) = EVENT_COMPRESSED_LOOP_START;
            break;
        case META_LOOP_END:
            read_loop_end(rdram, sequence, track);
            MEM_H(EVENT_TYPE, event) = EVENT_COMPRESSED_LOOP_END;
            break;
        default: return;
    }
    MEM_B(COMPRESSED_SEQUENCE_STATUSES + track, sequence) = 0;
}

static void read_midi_event(uint8_t* rdram, gpr sequence, uint32_t track, uint32_t first, gpr event) {
    MEM_H(EVENT_TYPE, event) = EVENT_SEQUENCE_MIDI;
    uint32_t status = MEM_BU(COMPRESSED_SEQUENCE_STATUSES + track, sequence);
    uint32_t value = first;
    if ((first & MIDI_STATUS_FLAG) != 0) {
        status = first;
        value = read_track_byte(rdram, sequence, track);
        MEM_B(COMPRESSED_SEQUENCE_STATUSES + track, sequence) = (int8_t)status;
    }
    MEM_B(MIDI_EVENT_STATUS, event) = (int8_t)status;
    MEM_B(MIDI_EVENT_FIRST_BYTE, event) = (int8_t)value;
    const uint32_t message = status & MIDI_STATUS_MASK;
    if (message == MIDI_PROGRAM_CHANGE || message == MIDI_CHANNEL_PRESSURE) {
        MEM_B(MIDI_EVENT_SECOND_BYTE, event) = 0;
        return;
    }
    MEM_B(MIDI_EVENT_SECOND_BYTE, event) = (int8_t)read_track_byte(rdram, sequence, track);
    if (message == MIDI_NOTE_ON) MEM_W(MIDI_EVENT_DURATION, event) = (int32_t)read_track_number(rdram, sequence, track);
}

void aero_read_sequence_event(uint8_t* rdram, recomp_context* ctx) {
    const gpr sequence = ctx->r4;
    const gpr event = ctx->r5;
    uint32_t track = 0;
    const uint32_t delta = next_track(rdram, sequence, &track);
    const uint32_t first = read_track_byte(rdram, sequence, track);
    if (first == MIDI_META) read_meta_event(rdram, sequence, track, event);
    else read_midi_event(rdram, sequence, track, first, event);

    MEM_W(MIDI_EVENT_TICKS, event) = (int32_t)delta;
    MEM_W(COMPRESSED_SEQUENCE_LAST_DELTA, sequence) = (int32_t)delta;
    MEM_W(COMPRESSED_SEQUENCE_TICKS, sequence) =
        (int32_t)((uint32_t)MEM_W(COMPRESSED_SEQUENCE_TICKS, sequence) + delta);
    if (MEM_H(EVENT_TYPE, event) != EVENT_TRACK_END) {
        const uint32_t wait = read_track_number(rdram, sequence, track);
        const gpr track_delta = ADD32(sequence, COMPRESSED_SEQUENCE_TRACK_DELTAS + track * TICK_BYTES);
        POINTEE_W(track_delta) = (int32_t)((uint32_t)POINTEE_W(track_delta) + wait);
    }
    MEM_W(COMPRESSED_SEQUENCE_DELTA_PENDING, sequence) = 1;
}

void aero_open_sequence(uint8_t* rdram, recomp_context* ctx) {
    const gpr sequence = ctx->r4;
    const gpr file = ctx->r5;
    MEM_W(COMPRESSED_SEQUENCE_FILE, sequence) = (int32_t)file;
    MEM_W(COMPRESSED_SEQUENCE_TRACKS, sequence) = 0;
    MEM_W(COMPRESSED_SEQUENCE_LAST_DELTA, sequence) = 0;
    MEM_W(COMPRESSED_SEQUENCE_TICKS, sequence) = 0;
    MEM_W(COMPRESSED_SEQUENCE_DELTA_PENDING, sequence) = 1;
    for (uint32_t track = 0; track < COMPRESSED_SEQUENCE_TRACK_COUNT; ++track) {
        MEM_B(COMPRESSED_SEQUENCE_STATUSES + track, sequence) = 0;
        MEM_W(COMPRESSED_SEQUENCE_REPEAT_CURSORS + track * CURSOR_BYTES, sequence) = 0;
        MEM_B(COMPRESSED_SEQUENCE_REPEAT_LENGTHS + track, sequence) = 0;
        const int32_t offset = ELEMENT_W((gpr)(int32_t)MEM_W(COMPRESSED_SEQUENCE_FILE, sequence), track);
        if (offset == 0) {
            MEM_W(COMPRESSED_SEQUENCE_CURSORS + track * CURSOR_BYTES, sequence) = 0;
            continue;
        }
        MEM_W(COMPRESSED_SEQUENCE_TRACKS, sequence) = MEM_W(COMPRESSED_SEQUENCE_TRACKS, sequence) | 1 << track;
        MEM_W(COMPRESSED_SEQUENCE_CURSORS + track * CURSOR_BYTES, sequence) = (int32_t)ADD32(file, offset);
        MEM_W(COMPRESSED_SEQUENCE_TRACK_DELTAS + track * TICK_BYTES, sequence) =
            (int32_t)read_track_number(rdram, sequence, track);
    }
    const float division = aero_u32_to_float((uint32_t)MEM_W(FILE_DIVISION, MEM_W(COMPRESSED_SEQUENCE_FILE, sequence)));
    aero_guest_store_f32(rdram, sequence, COMPRESSED_SEQUENCE_BEATS_PER_TICK, (float)(1.0 / (double)division));
}

void aero_next_sequence_delta(uint8_t* rdram, recomp_context* ctx) {
    const gpr sequence = ctx->r4;
    const gpr result = ctx->r5;
    ctx->r2 = 0;
    if (MEM_W(COMPRESSED_SEQUENCE_TRACKS, sequence) == 0) return;
    uint32_t track = 0;
    const uint32_t delta = next_track(rdram, sequence, &track);
    MEM_W(COMPRESSED_SEQUENCE_DELTA_PENDING, sequence) = 0;
    POINTEE_W(result) = (int32_t)delta;
    ctx->r2 = 1;
}

static gpr begin_player_event(uint8_t* rdram, recomp_context* ctx, int16_t type) {
    enum { FRAME = 0x28, EVENT = 0x18 };
    ctx->r29 = ADD32(ctx->r29, -FRAME);
    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_H(EVENT_TYPE, event) = type;
    return event;
}

static void post_player_event(uint8_t* rdram, recomp_context* ctx, gpr player, gpr event) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_post_audio_event), ADD32(player, SEQPLAYER_EVENT_QUEUE), event, 0, 0);
}

void aero_set_player_volume(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = ctx->r29;
    const int16_t volume = (int16_t)ctx->r5;
    const gpr event = begin_player_event(rdram, ctx, EVENT_PLAYER_VOLUME);
    MEM_H(VOLUME_EVENT_VOLUME, event) = volume;
    post_player_event(rdram, ctx, ctx->r4, event);
    ctx->r29 = caller_stack;
}

void aero_set_player_sequence(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = ctx->r29;
    const gpr sequence = ctx->r5;
    const gpr event = begin_player_event(rdram, ctx, EVENT_PLAYER_SEQUENCE);
    MEM_W(SEQUENCE_EVENT_SEQUENCE, event) = (int32_t)sequence;
    post_player_event(rdram, ctx, ctx->r4, event);
    ctx->r29 = caller_stack;
}

void aero_play_sequence(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = ctx->r29;
    post_player_event(rdram, ctx, ctx->r4, begin_player_event(rdram, ctx, EVENT_PLAYER_PLAY));
    ctx->r29 = caller_stack;
}

void aero_stop_sequence(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = ctx->r29;
    post_player_event(rdram, ctx, ctx->r4, begin_player_event(rdram, ctx, EVENT_PLAYER_STOPPING));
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
    MARKER_CURSORS = 0x0C,
    MARKER_REPEAT_CURSORS = 0x4C,
    MARKER_REPEAT_LENGTHS = 0x8C,
    MARKER_STATUSES = 0x9C,
    MARKER_TRACK_DELTAS = 0xAC,
};

static void save_sequence_marker(uint8_t* rdram, gpr sequence, gpr marker) {
    MEM_W(MARKER_TRACKS, marker) = MEM_W(COMPRESSED_SEQUENCE_TRACKS, sequence);
    MEM_W(MARKER_TICKS, marker) = MEM_W(COMPRESSED_SEQUENCE_TICKS, sequence);
    MEM_W(MARKER_LAST_DELTA, marker) = MEM_W(COMPRESSED_SEQUENCE_LAST_DELTA, sequence);
    for (uint32_t track = 0; track < COMPRESSED_SEQUENCE_TRACK_COUNT; ++track) {
        const uint32_t word = track * CURSOR_BYTES;
        MEM_W(MARKER_CURSORS + word, marker) = MEM_W(COMPRESSED_SEQUENCE_CURSORS + word, sequence);
        MEM_W(MARKER_REPEAT_CURSORS + word, marker) = MEM_W(COMPRESSED_SEQUENCE_REPEAT_CURSORS + word, sequence);
        MEM_B(MARKER_REPEAT_LENGTHS + track, marker) = MEM_B(COMPRESSED_SEQUENCE_REPEAT_LENGTHS + track, sequence);
        MEM_B(MARKER_STATUSES + track, marker) = MEM_B(COMPRESSED_SEQUENCE_STATUSES + track, sequence);
        MEM_W(MARKER_TRACK_DELTAS + word, marker) = MEM_W(COMPRESSED_SEQUENCE_TRACK_DELTAS + word, sequence);
    }
}

void aero_save_sequence_marker(uint8_t* rdram, recomp_context* ctx) { save_sequence_marker(rdram, ctx->r4, ctx->r5); }

void aero_restore_sequence_marker(uint8_t* rdram, recomp_context* ctx) {
    const gpr sequence = ctx->r4;
    const gpr marker = ctx->r5;
    MEM_W(COMPRESSED_SEQUENCE_TRACKS, sequence) = MEM_W(MARKER_TRACKS, marker);
    MEM_W(COMPRESSED_SEQUENCE_TICKS, sequence) = MEM_W(MARKER_TICKS, marker);
    MEM_W(COMPRESSED_SEQUENCE_LAST_DELTA, sequence) = MEM_W(MARKER_LAST_DELTA, marker);
    for (uint32_t track = 0; track < COMPRESSED_SEQUENCE_TRACK_COUNT; ++track) {
        const uint32_t word = track * CURSOR_BYTES;
        MEM_W(COMPRESSED_SEQUENCE_CURSORS + word, sequence) = MEM_W(MARKER_CURSORS + word, marker);
        MEM_W(COMPRESSED_SEQUENCE_REPEAT_CURSORS + word, sequence) = MEM_W(MARKER_REPEAT_CURSORS + word, marker);
        MEM_B(COMPRESSED_SEQUENCE_REPEAT_LENGTHS + track, sequence) = MEM_B(MARKER_REPEAT_LENGTHS + track, marker);
        MEM_B(COMPRESSED_SEQUENCE_STATUSES + track, sequence) = MEM_B(MARKER_STATUSES + track, marker);
        MEM_W(COMPRESSED_SEQUENCE_TRACK_DELTAS + word, sequence) = MEM_W(MARKER_TRACK_DELTAS + word, marker);
    }
}

void aero_mark_sequence_ticks(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x150, SCRATCH_SEQUENCE = 0x48, EVENT = 0x140 };
    const gpr marker = ctx->r5;
    const uint32_t wanted = (uint32_t)ctx->r6;
    const gpr file = MEM_W(COMPRESSED_SEQUENCE_FILE, ctx->r4);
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
    } while (MEM_H(EVENT_TYPE, event) != EVENT_SEQUENCE_END &&
             (uint32_t)MEM_W(COMPRESSED_SEQUENCE_TICKS, sequence) < wanted);
    ctx->r29 = caller_stack;
}

void aero_get_sequence_ticks(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = MEM_W(COMPRESSED_SEQUENCE_TICKS, ctx->r4);
}

static double file_division(uint8_t* rdram, gpr sequence) {
    return (double)(uint32_t)MEM_W(FILE_DIVISION, MEM_W(COMPRESSED_SEQUENCE_FILE, sequence));
}

void aero_seconds_to_track_ticks(uint8_t* rdram, recomp_context* ctx) {
    const double microseconds = (double)aero_word_to_float(ctx->r5) * (double)MICROSECONDS_PER_SECOND;
    const double scaled = microseconds * file_division(rdram, ctx->r4);
    ctx->r2 = S32(aero_double_to_u32(scaled / (double)(uint32_t)ctx->r6));
}

void aero_track_ticks_to_seconds(uint8_t* rdram, recomp_context* ctx) {
    const float elapsed = (float)(int32_t)ctx->r5 * aero_u32_to_float((uint32_t)ctx->r6);
    const uint32_t division = (uint32_t)MEM_W(FILE_DIVISION, MEM_W(COMPRESSED_SEQUENCE_FILE, ctx->r4));
    ctx->f0.fl = (float)((double)elapsed / ((double)aero_u32_to_float(division) * (double)MICROSECONDS_PER_SECOND));
}

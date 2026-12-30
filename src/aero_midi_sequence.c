#include "aero_libaudio.h"

enum {
    HEADER_CHUNK = 0x4D546864,
    TRACK_CHUNK = 0x4D54726B,

    TEMPO_DATA_BYTES = 4,
    TRACK_END_DATA_BYTES = 1,

    CHUNK_WORD_BYTES = 4,
    CHUNK_HALF_BYTES = 2,
};

void aero_get_sequence_marker(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(MIDI_MARKER_CURSOR, ctx->r5) = MEM_W(MIDI_SEQUENCE_CURSOR, ctx->r4);
    MEM_H(MIDI_MARKER_STATUS, ctx->r5) = MEM_H(MIDI_SEQUENCE_STATUS, ctx->r4);
    MEM_W(MIDI_MARKER_LAST_TICKS, ctx->r5) = MEM_W(MIDI_SEQUENCE_TICKS, ctx->r4);
}

void aero_set_sequence_marker(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(MIDI_SEQUENCE_CURSOR, ctx->r4) = MEM_W(MIDI_MARKER_CURSOR, ctx->r5);
    MEM_H(MIDI_SEQUENCE_STATUS, ctx->r4) = MEM_H(MIDI_MARKER_STATUS, ctx->r5);
    MEM_W(MIDI_SEQUENCE_TICKS, ctx->r4) = MEM_W(MIDI_MARKER_LAST_TICKS, ctx->r5);
}

void aero_sequence_ticks(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = MEM_W(MIDI_SEQUENCE_TICKS, ctx->r4); }

static uint8_t read_byte(uint8_t* rdram, gpr sequence) {
    const gpr position = MEM_W(MIDI_SEQUENCE_CURSOR, sequence);
    const uint8_t value = POINTEE_BU(position);
    MEM_W(MIDI_SEQUENCE_CURSOR, sequence) = (int32_t)ADD32(position, sizeof(uint8_t));
    return value;
}

static uint32_t read_ticks(uint8_t* rdram, gpr sequence) {
    uint32_t byte = read_byte(rdram, sequence);
    uint32_t value = byte & MIDI_NUMBER_MASK;
    while (byte & MIDI_NUMBER_CONTINUES) {
        byte = read_byte(rdram, sequence);
        value = (value << MIDI_NUMBER_BITS) + (byte & MIDI_NUMBER_MASK);
    }
    return value;
}

void aero_read_sequence_ticks(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = S32(read_ticks(rdram, ctx->r4)); }

static void read_meta_event(uint8_t* rdram, gpr sequence, gpr event, uint32_t ticks) {
    const uint8_t type = read_byte(rdram, sequence);
    if (type == MIDI_META_TEMPO || type == MIDI_META_TRACK_END) {
        const int bytes = type == MIDI_META_TEMPO ? TEMPO_DATA_BYTES : TRACK_END_DATA_BYTES;
        MEM_H(EVENT_TYPE, event) = type == MIDI_META_TEMPO ? EVENT_TEMPO : EVENT_SEQUENCE_END;
        MEM_W(MIDI_EVENT_TICKS, event) = (int32_t)ticks;
        MEM_B(MIDI_EVENT_STATUS, event) = (int8_t)MIDI_META;
        MEM_B(TEMPO_EVENT_META_TYPE, event) = (int8_t)type;
        for (int i = 0; i < bytes; ++i) MEM_B(TEMPO_EVENT_LENGTH + i, event) = (int8_t)read_byte(rdram, sequence);
    }
    MEM_H(MIDI_SEQUENCE_STATUS, sequence) = 0;
}

static int has_second_byte(uint32_t status) {
    const uint32_t kind = status & MIDI_STATUS_MASK;
    return kind != MIDI_PROGRAM_CHANGE && kind != MIDI_CHANNEL_PRESSURE;
}

void aero_read_midi_event(uint8_t* rdram, recomp_context* ctx) {
    const gpr sequence = ctx->r4;
    const gpr event = ctx->r5;
    const uint32_t ticks = read_ticks(rdram, sequence);
    MEM_W(MIDI_SEQUENCE_TICKS, sequence) = (int32_t)((uint32_t)MEM_W(MIDI_SEQUENCE_TICKS, sequence) + ticks);
    const uint8_t byte = read_byte(rdram, sequence);
    if (byte == MIDI_META) {
        read_meta_event(rdram, sequence, event, ticks);
        return;
    }
    MEM_H(EVENT_TYPE, event) = EVENT_SEQUENCE_MIDI;
    MEM_W(MIDI_EVENT_TICKS, event) = (int32_t)ticks;
    if (byte & MIDI_STATUS_FLAG) {
        MEM_B(MIDI_EVENT_STATUS, event) = (int8_t)byte;
        MEM_B(MIDI_EVENT_FIRST_BYTE, event) = (int8_t)read_byte(rdram, sequence);
        MEM_H(MIDI_SEQUENCE_STATUS, sequence) = byte;
    } else {
        MEM_B(MIDI_EVENT_FIRST_BYTE, event) = (int8_t)byte;
        MEM_B(MIDI_EVENT_STATUS, event) = (int8_t)MEM_H(MIDI_SEQUENCE_STATUS, sequence);
    }
    const int two_bytes = has_second_byte(MEM_BU(MIDI_EVENT_STATUS, event));
    MEM_B(MIDI_EVENT_SECOND_BYTE, event) = two_bytes ? (int8_t)read_byte(rdram, sequence) : 0;
}

void aero_next_sequence_ticks(uint8_t* rdram, recomp_context* ctx) {
    const gpr sequence = ctx->r4;
    const gpr result = ctx->r5;
    const uint32_t end =
        (uint32_t)MEM_W(MIDI_SEQUENCE_BASE, sequence) + (uint32_t)MEM_W(MIDI_SEQUENCE_LENGTH, sequence);
    const int32_t position = MEM_W(MIDI_SEQUENCE_CURSOR, sequence);
    ctx->r2 = 0;
    if ((uint32_t)position >= end) return;
    POINTEE_W(result) = (int32_t)read_ticks(rdram, sequence);
    MEM_W(MIDI_SEQUENCE_CURSOR, sequence) = position;
    ctx->r2 = 1;
}

static void mark_sequence_start(uint8_t* rdram, gpr sequence, gpr marker) {
    const int32_t track = MEM_W(MIDI_SEQUENCE_TRACK, sequence);
    MEM_H(MIDI_MARKER_STATUS, marker) = 0;
    MEM_W(MIDI_MARKER_LAST_TICKS, marker) = 0;
    MEM_W(MIDI_MARKER_CURRENT_TICKS, marker) = 0;
    MEM_W(MIDI_MARKER_CURSOR, marker) = track;
}

void aero_find_sequence_marker(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x60, EVENT = 0x50 };
    const gpr sequence = ctx->r4;
    const gpr marker = ctx->r5;
    const uint32_t wanted = (uint32_t)ctx->r6;
    if (wanted == 0) {
        mark_sequence_start(rdram, sequence, marker);
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr event = ADD32(ctx->r29, EVENT);
    const int32_t saved_position = MEM_W(MIDI_SEQUENCE_CURSOR, sequence);
    const int16_t saved_status = MEM_H(MIDI_SEQUENCE_STATUS, sequence);
    const int32_t saved_ticks = MEM_W(MIDI_SEQUENCE_TICKS, sequence);
    const int32_t track = MEM_W(MIDI_SEQUENCE_TRACK, sequence);
    int32_t position, ticks;
    int16_t status;
    MEM_H(MIDI_SEQUENCE_STATUS, sequence) = 0;
    MEM_W(MIDI_SEQUENCE_TICKS, sequence) = 0;
    MEM_W(MIDI_SEQUENCE_CURSOR, sequence) = track;
    do {
        position = MEM_W(MIDI_SEQUENCE_CURSOR, sequence);
        status = MEM_H(MIDI_SEQUENCE_STATUS, sequence);
        ticks = MEM_W(MIDI_SEQUENCE_TICKS, sequence);
        ctx->r4 = sequence;
        ctx->r5 = event;
        aero_read_midi_event(rdram, ctx);
        if (MEM_H(EVENT_TYPE, event) == EVENT_SEQUENCE_END) {
            position = MEM_W(MIDI_SEQUENCE_CURSOR, sequence);
            status = MEM_H(MIDI_SEQUENCE_STATUS, sequence);
            ticks = MEM_W(MIDI_SEQUENCE_TICKS, sequence);
            break;
        }
    } while ((uint32_t)MEM_W(MIDI_SEQUENCE_TICKS, sequence) < wanted);
    MEM_W(MIDI_MARKER_CURSOR, marker) = position;
    MEM_H(MIDI_MARKER_STATUS, marker) = status;
    MEM_W(MIDI_MARKER_LAST_TICKS, marker) = ticks;
    MEM_W(MIDI_MARKER_CURRENT_TICKS, marker) = MEM_W(MIDI_SEQUENCE_TICKS, sequence);
    MEM_W(MIDI_SEQUENCE_CURSOR, sequence) = saved_position;
    MEM_H(MIDI_SEQUENCE_STATUS, sequence) = saved_status;
    MEM_W(MIDI_SEQUENCE_TICKS, sequence) = saved_ticks;
    ctx->r29 = caller_stack;
}

void aero_seconds_to_sequence_ticks(uint8_t* rdram, recomp_context* ctx) {
    const double microseconds = (double)aero_word_to_float(ctx->r5) * (double)MICROSECONDS_PER_SECOND;
    const double divided = microseconds * (double)MEM_H(MIDI_SEQUENCE_DIVISION, ctx->r4);
    ctx->r2 = S32(aero_double_to_u32(divided / (double)(uint32_t)ctx->r6));
}

void aero_sequence_ticks_to_seconds(uint8_t* rdram, recomp_context* ctx) {
    const float elapsed = (float)(int32_t)ctx->r5 * aero_u32_to_float((uint32_t)ctx->r6);
    const double ticks_per_beat =
        (double)(float)MEM_H(MIDI_SEQUENCE_DIVISION, ctx->r4) * (double)MICROSECONDS_PER_SECOND;
    ctx->f0.fl = (float)((double)elapsed / ticks_per_beat);
}

static uint32_t read_big_endian(uint8_t* rdram, gpr sequence, int bytes) {
    uint32_t value = 0;
    while (bytes-- > 0) value = value << 8 | read_byte(rdram, sequence);
    return value;
}

void aero_read_sequence_word(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = S32(read_big_endian(rdram, ctx->r4, CHUNK_WORD_BYTES));
}

void aero_read_sequence_half(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = (int16_t)read_big_endian(rdram, ctx->r4, CHUNK_HALF_BYTES);
}

void aero_open_midi_sequence(uint8_t* rdram, recomp_context* ctx) {
    enum { SINGLE_TRACK_FORMAT = 0, ONE_TRACK = 1, TIMECODE_DIVISION = 0x8000 };
    const gpr sequence = ctx->r4;
    const int32_t data = (int32_t)ctx->r5;
    MEM_W(MIDI_SEQUENCE_BASE, sequence) = data;
    MEM_W(MIDI_SEQUENCE_LENGTH, sequence) = (int32_t)ctx->r6;
    MEM_H(MIDI_SEQUENCE_STATUS, sequence) = 0;
    MEM_W(MIDI_SEQUENCE_TICKS, sequence) = 0;
    MEM_W(MIDI_SEQUENCE_CURSOR, sequence) = data;
    if (read_big_endian(rdram, sequence, CHUNK_WORD_BYTES) != HEADER_CHUNK) return;
    read_big_endian(rdram, sequence, CHUNK_WORD_BYTES);
    if (read_big_endian(rdram, sequence, CHUNK_HALF_BYTES) != SINGLE_TRACK_FORMAT) return;
    if (read_big_endian(rdram, sequence, CHUNK_HALF_BYTES) != ONE_TRACK) return;
    MEM_H(MIDI_SEQUENCE_DIVISION, sequence) = (int16_t)read_big_endian(rdram, sequence, CHUNK_HALF_BYTES);
    const int16_t division = MEM_H(MIDI_SEQUENCE_DIVISION, sequence);
    if ((division & TIMECODE_DIVISION) != 0) return;
    aero_guest_store_f32(rdram, sequence, MIDI_SEQUENCE_BEATS_PER_TICK, (float)(1.0 / (double)(float)division));
    if (read_big_endian(rdram, sequence, CHUNK_WORD_BYTES) != TRACK_CHUNK) return;
    read_big_endian(rdram, sequence, CHUNK_WORD_BYTES);
    MEM_W(MIDI_SEQUENCE_TRACK, sequence) = MEM_W(MIDI_SEQUENCE_CURSOR, sequence);
}

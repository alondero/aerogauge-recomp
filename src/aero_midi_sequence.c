#include "aero_guest_math.h"

enum {
    SEQUENCE_BASE = 0x00,
    SEQUENCE_TRACK = 0x04,
    SEQUENCE_POSITION = 0x08,
    SEQUENCE_TICKS = 0x0C,
    SEQUENCE_LENGTH = 0x10,
    SEQUENCE_TICK_LENGTH = 0x14,
    SEQUENCE_DIVISION = 0x18,
    SEQUENCE_STATUS = 0x1A,

    MARKER_POSITION = 0x00,
    MARKER_TICKS = 0x04,
    MARKER_REACHED_TICKS = 0x08,
    MARKER_STATUS = 0x0C,

    EVENT_TYPE = 0x00,
    EVENT_TICKS = 0x04,
    EVENT_STATUS = 0x08,
    EVENT_FIRST = 0x09,
    EVENT_SECOND = 0x0A,

    HEADER_CHUNK = 0x4D546864,
    TRACK_CHUNK = 0x4D54726B,

    READ_MIDI = 1,
    READ_TEMPO = 3,
    READ_END = 4,

    META_EVENT = 0xFF,
    META_TEMPO = 0x51,
    META_END = 0x2F,
};

void aero_get_sequence_marker(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(MARKER_POSITION, ctx->r5) = MEM_W(SEQUENCE_POSITION, ctx->r4);
    MEM_H(MARKER_STATUS, ctx->r5) = MEM_H(SEQUENCE_STATUS, ctx->r4);
    MEM_W(MARKER_TICKS, ctx->r5) = MEM_W(SEQUENCE_TICKS, ctx->r4);
}

void aero_set_sequence_marker(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(SEQUENCE_POSITION, ctx->r4) = MEM_W(MARKER_POSITION, ctx->r5);
    MEM_H(SEQUENCE_STATUS, ctx->r4) = MEM_H(MARKER_STATUS, ctx->r5);
    MEM_W(SEQUENCE_TICKS, ctx->r4) = MEM_W(MARKER_TICKS, ctx->r5);
}

void aero_sequence_ticks(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = MEM_W(SEQUENCE_TICKS, ctx->r4); }

static uint8_t read_byte(uint8_t* rdram, gpr sequence) {
    const gpr position = MEM_W(SEQUENCE_POSITION, sequence);
    const uint8_t value = MEM_BU(0, position);
    MEM_W(SEQUENCE_POSITION, sequence) = (int32_t)ADD32(position, 1);
    return value;
}

static uint32_t read_ticks(uint8_t* rdram, gpr sequence) {
    uint32_t byte = read_byte(rdram, sequence);
    uint32_t value = byte & 0x7F;
    while (byte & 0x80) {
        byte = read_byte(rdram, sequence);
        value = (value << 7) + (byte & 0x7F);
    }
    return value;
}

void aero_read_sequence_ticks(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = S32(read_ticks(rdram, ctx->r4)); }

static void read_meta_event(uint8_t* rdram, gpr sequence, gpr event, uint32_t ticks) {
    const uint8_t type = read_byte(rdram, sequence);
    if (type == META_TEMPO || type == META_END) {
        const int bytes = type == META_TEMPO ? 4 : 1;
        MEM_H(EVENT_TYPE, event) = type == META_TEMPO ? READ_TEMPO : READ_END;
        MEM_W(EVENT_TICKS, event) = (int32_t)ticks;
        MEM_B(EVENT_STATUS, event) = (int8_t)META_EVENT;
        MEM_B(EVENT_FIRST, event) = (int8_t)type;
        for (int i = 0; i < bytes; ++i) MEM_B(EVENT_SECOND + i, event) = (int8_t)read_byte(rdram, sequence);
    }
    MEM_H(SEQUENCE_STATUS, sequence) = 0;
}

static int has_second_byte(uint32_t status) {
    const uint32_t kind = status & 0xF0;
    return kind != 0xC0 && kind != 0xD0;
}

void aero_read_midi_event(uint8_t* rdram, recomp_context* ctx) {
    const gpr sequence = ctx->r4;
    const gpr event = ctx->r5;
    const uint32_t ticks = read_ticks(rdram, sequence);
    MEM_W(SEQUENCE_TICKS, sequence) = (int32_t)((uint32_t)MEM_W(SEQUENCE_TICKS, sequence) + ticks);
    const uint8_t byte = read_byte(rdram, sequence);
    if (byte == META_EVENT) {
        read_meta_event(rdram, sequence, event, ticks);
        return;
    }
    MEM_H(EVENT_TYPE, event) = READ_MIDI;
    MEM_W(EVENT_TICKS, event) = (int32_t)ticks;
    if (byte & 0x80) {
        MEM_B(EVENT_STATUS, event) = (int8_t)byte;
        MEM_B(EVENT_FIRST, event) = (int8_t)read_byte(rdram, sequence);
        MEM_H(SEQUENCE_STATUS, sequence) = byte;
    } else {
        MEM_B(EVENT_FIRST, event) = (int8_t)byte;
        MEM_B(EVENT_STATUS, event) = (int8_t)MEM_H(SEQUENCE_STATUS, sequence);
    }
    const int two_bytes = has_second_byte(MEM_BU(EVENT_STATUS, event));
    MEM_B(EVENT_SECOND, event) = two_bytes ? (int8_t)read_byte(rdram, sequence) : 0;
}

void aero_next_sequence_ticks(uint8_t* rdram, recomp_context* ctx) {
    const gpr sequence = ctx->r4;
    const gpr result = ctx->r5;
    const uint32_t end = (uint32_t)MEM_W(SEQUENCE_BASE, sequence) + (uint32_t)MEM_W(SEQUENCE_LENGTH, sequence);
    const int32_t position = MEM_W(SEQUENCE_POSITION, sequence);
    ctx->r2 = 0;
    if ((uint32_t)position >= end) return;
    MEM_W(0, result) = (int32_t)read_ticks(rdram, sequence);
    MEM_W(SEQUENCE_POSITION, sequence) = position;
    ctx->r2 = 1;
}

static void mark_sequence_start(uint8_t* rdram, gpr sequence, gpr marker) {
    const int32_t track = MEM_W(SEQUENCE_TRACK, sequence);
    MEM_H(MARKER_STATUS, marker) = 0;
    MEM_W(MARKER_TICKS, marker) = 0;
    MEM_W(MARKER_REACHED_TICKS, marker) = 0;
    MEM_W(MARKER_POSITION, marker) = track;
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
    const int32_t saved_position = MEM_W(SEQUENCE_POSITION, sequence);
    const int16_t saved_status = MEM_H(SEQUENCE_STATUS, sequence);
    const int32_t saved_ticks = MEM_W(SEQUENCE_TICKS, sequence);
    const int32_t track = MEM_W(SEQUENCE_TRACK, sequence);
    int32_t position, ticks;
    int16_t status;
    MEM_H(SEQUENCE_STATUS, sequence) = 0;
    MEM_W(SEQUENCE_TICKS, sequence) = 0;
    MEM_W(SEQUENCE_POSITION, sequence) = track;
    do {
        position = MEM_W(SEQUENCE_POSITION, sequence);
        status = MEM_H(SEQUENCE_STATUS, sequence);
        ticks = MEM_W(SEQUENCE_TICKS, sequence);
        ctx->r4 = sequence;
        ctx->r5 = event;
        aero_read_midi_event(rdram, ctx);
        if (MEM_H(EVENT_TYPE, event) == READ_END) {
            position = MEM_W(SEQUENCE_POSITION, sequence);
            status = MEM_H(SEQUENCE_STATUS, sequence);
            ticks = MEM_W(SEQUENCE_TICKS, sequence);
            break;
        }
    } while ((uint32_t)MEM_W(SEQUENCE_TICKS, sequence) < wanted);
    MEM_W(MARKER_POSITION, marker) = position;
    MEM_H(MARKER_STATUS, marker) = status;
    MEM_W(MARKER_TICKS, marker) = ticks;
    MEM_W(MARKER_REACHED_TICKS, marker) = MEM_W(SEQUENCE_TICKS, sequence);
    MEM_W(SEQUENCE_POSITION, sequence) = saved_position;
    MEM_H(SEQUENCE_STATUS, sequence) = saved_status;
    MEM_W(SEQUENCE_TICKS, sequence) = saved_ticks;
    ctx->r29 = caller_stack;
}

void aero_seconds_to_sequence_ticks(uint8_t* rdram, recomp_context* ctx) {
    const double microseconds = (double)aero_word_to_float(ctx->r5) * 1000000.0;
    const double divided = microseconds * (double)MEM_H(SEQUENCE_DIVISION, ctx->r4);
    ctx->r2 = S32(aero_double_to_u32(divided / (double)(uint32_t)ctx->r6));
}

void aero_sequence_ticks_to_seconds(uint8_t* rdram, recomp_context* ctx) {
    const float elapsed = (float)(int32_t)ctx->r5 * aero_u32_to_float((uint32_t)ctx->r6);
    const double ticks_per_beat = (double)(float)MEM_H(SEQUENCE_DIVISION, ctx->r4) * 1000000.0;
    ctx->f0.fl = (float)((double)elapsed / ticks_per_beat);
}

static uint32_t read_big_endian(uint8_t* rdram, gpr sequence, int bytes) {
    uint32_t value = 0;
    while (bytes-- > 0) value = value << 8 | read_byte(rdram, sequence);
    return value;
}

void aero_read_sequence_word(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = S32(read_big_endian(rdram, ctx->r4, 4));
}

void aero_read_sequence_half(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = (int16_t)read_big_endian(rdram, ctx->r4, 2);
}

void aero_open_midi_sequence(uint8_t* rdram, recomp_context* ctx) {
    enum { SINGLE_TRACK_FORMAT = 0, ONE_TRACK = 1, TIMECODE_DIVISION = 0x8000 };
    const gpr sequence = ctx->r4;
    const int32_t data = (int32_t)ctx->r5;
    MEM_W(SEQUENCE_BASE, sequence) = data;
    MEM_W(SEQUENCE_LENGTH, sequence) = (int32_t)ctx->r6;
    MEM_H(SEQUENCE_STATUS, sequence) = 0;
    MEM_W(SEQUENCE_TICKS, sequence) = 0;
    MEM_W(SEQUENCE_POSITION, sequence) = data;
    if (read_big_endian(rdram, sequence, 4) != HEADER_CHUNK) return;
    read_big_endian(rdram, sequence, 4);
    if (read_big_endian(rdram, sequence, 2) != SINGLE_TRACK_FORMAT) return;
    if (read_big_endian(rdram, sequence, 2) != ONE_TRACK) return;
    MEM_H(SEQUENCE_DIVISION, sequence) = (int16_t)read_big_endian(rdram, sequence, 2);
    const int16_t division = MEM_H(SEQUENCE_DIVISION, sequence);
    if ((division & TIMECODE_DIVISION) != 0) return;
    aero_guest_store_f32(rdram, sequence, SEQUENCE_TICK_LENGTH, (float)(1.0 / (double)(float)division));
    if (read_big_endian(rdram, sequence, 4) != TRACK_CHUNK) return;
    read_big_endian(rdram, sequence, 4);
    MEM_W(SEQUENCE_TRACK, sequence) = MEM_W(SEQUENCE_POSITION, sequence);
}

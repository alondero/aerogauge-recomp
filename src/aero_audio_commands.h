#ifndef AERO_AUDIO_COMMANDS_H
#define AERO_AUDIO_COMMANDS_H

#include "aero_libaudio.h"

enum {
    AUDIO_DECODE = 0x01,
    AUDIO_CLEAR = 0x02,
    AUDIO_MIX_ENVELOPE = 0x03,
    AUDIO_LOAD = 0x04,
    AUDIO_RESAMPLE = 0x05,
    AUDIO_SAVE = 0x06,
    AUDIO_SET_SEGMENT = 0x07,
    AUDIO_SET_BUFFER = 0x08,
    AUDIO_SET_VOLUME = 0x09,
    AUDIO_MOVE = 0x0A,
    AUDIO_LOAD_CODEBOOK = 0x0B,
    AUDIO_MIX = 0x0C,
    AUDIO_INTERLEAVE = 0x0D,
    AUDIO_FILTER = 0x0E,
    AUDIO_SET_LOOP = 0x0F,

    AUDIO_FLAG_START = 0x01,
    AUDIO_FLAG_LOOP = 0x02,
    AUDIO_FLAG_LEFT = 0x02,
    AUDIO_FLAG_VOLUME = 0x04,
    AUDIO_FLAG_AUXILIARY = 0x08,
    AUDIO_FLAGS_MASK = 0xFF,

    BUFFER_SCRATCH_FIRST = 0x000,
    BUFFER_SCRATCH_SECOND = 0x140,
    BUFFER_SCRATCH_RESAMPLED = 0x280,
    BUFFER_DECODED = 0x140,
    BUFFER_LEFT = 0x440,
    BUFFER_RIGHT = 0x580,
    BUFFER_AUXILIARY_LEFT = 0x6C0,
    BUFFER_AUXILIARY_RIGHT = 0x800,

    AUDIO_COMMAND_OPERAND = 4,
    AUDIO_COMMAND_SIZE = 8,
    AUDIO_COMMAND_SIZE_SHIFT = 3,
    RENDER_COMMANDS = STACK_ARGUMENT(4),
};

static inline uint32_t aero_halves(uint32_t high, uint32_t low) { return high << 16 | (low & 0xFFFFu); }

static inline uint32_t aero_audio_header(uint32_t type, uint32_t parameter) {
    return type << 24 | (parameter & 0xFFFFFFu);
}

static inline gpr aero_audio_command(uint8_t* rdram, gpr list, uint32_t type, uint32_t parameter, uint32_t operand) {
    POINTEE_W(list) = (int32_t)aero_audio_header(type, parameter);
    MEM_W(AUDIO_COMMAND_OPERAND, list) = (int32_t)operand;
    return ADD32(list, AUDIO_COMMAND_SIZE);
}

static inline gpr aero_audio_set_segment(uint8_t* rdram, gpr list, uint32_t segment, uint32_t base) {
    return aero_audio_command(rdram, list, AUDIO_SET_SEGMENT, 0, segment << 24 | base);
}

static inline gpr aero_audio_clear(uint8_t* rdram, gpr list, uint32_t buffer, uint32_t bytes) {
    return aero_audio_command(rdram, list, AUDIO_CLEAR, buffer, bytes);
}

static inline gpr aero_audio_set_buffer(uint8_t* rdram, gpr list, uint32_t input, uint32_t output, uint32_t bytes) {
    return aero_audio_command(rdram, list, AUDIO_SET_BUFFER, input & 0xFFFFu, aero_halves(output, bytes));
}

static inline gpr aero_audio_set_other_buffers(uint8_t* rdram, gpr list, uint32_t right, uint32_t auxiliary_left,
                                               uint32_t auxiliary_right) {
    return aero_audio_command(rdram, list, AUDIO_SET_BUFFER, aero_halves(AUDIO_FLAG_AUXILIARY, right),
                              aero_halves(auxiliary_left, auxiliary_right));
}

static inline gpr aero_audio_set_volume(uint8_t* rdram, gpr list, uint32_t flags, uint32_t volume, uint32_t rate,
                                        uint32_t rate_fraction) {
    return aero_audio_command(rdram, list, AUDIO_SET_VOLUME, aero_halves(flags, volume),
                              aero_halves(rate, rate_fraction));
}

static inline gpr aero_audio_move(uint8_t* rdram, gpr list, uint32_t input, uint32_t output, uint32_t bytes) {
    return aero_audio_command(rdram, list, AUDIO_MOVE, input, aero_halves(output, bytes));
}

static inline gpr aero_audio_mix(uint8_t* rdram, gpr list, int16_t gain, uint32_t input, uint32_t output) {
    return aero_audio_command(rdram, list, AUDIO_MIX, (uint16_t)gain, aero_halves(input, output));
}

static inline gpr aero_audio_interleave(uint8_t* rdram, gpr list, uint32_t left, uint32_t right) {
    return aero_audio_command(rdram, list, AUDIO_INTERLEAVE, 0, aero_halves(left, right));
}

static inline gpr aero_audio_load_physical(uint8_t* rdram, gpr list, uint32_t physical_address) {
    return aero_audio_command(rdram, list, AUDIO_LOAD, 0, physical_address);
}

static inline gpr aero_audio_address_command(uint8_t* rdram, recomp_context* ctx, gpr list, uint32_t type,
                                             uint32_t parameter, gpr address) {
    POINTEE_W(list) = (int32_t)aero_audio_header(type, parameter);
    MEM_W(AUDIO_COMMAND_OPERAND, list) =
        (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(osVirtualToPhysical), address, 0, 0, 0);
    return ADD32(list, AUDIO_COMMAND_SIZE);
}

static inline gpr aero_audio_memory_command(uint8_t* rdram, recomp_context* ctx, gpr list, uint32_t type,
                                            uint32_t parameter, gpr owner, int32_t field) {
    POINTEE_W(list) = (int32_t)aero_audio_header(type, parameter);
    const gpr address = MEM_W(field, owner);
    MEM_W(AUDIO_COMMAND_OPERAND, list) =
        (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(osVirtualToPhysical), address, 0, 0, 0);
    return ADD32(list, AUDIO_COMMAND_SIZE);
}

static inline gpr aero_audio_load(uint8_t* rdram, recomp_context* ctx, gpr list, gpr address) {
    return aero_audio_address_command(rdram, ctx, list, AUDIO_LOAD, 0, address);
}

static inline gpr aero_audio_save(uint8_t* rdram, recomp_context* ctx, gpr list, gpr address) {
    return aero_audio_address_command(rdram, ctx, list, AUDIO_SAVE, 0, address);
}

static inline gpr aero_filter_render(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr buffer, int32_t samples,
                                     gpr offset, gpr list) {
    MEM_W(RENDER_COMMANDS, ctx->r29) = (int32_t)list;
    return aero_guest_result(rdram, ctx, MEM_W(FILTER_HANDLER, filter), filter, buffer, samples, offset);
}

static inline void aero_filter_set(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr type, gpr value) {
    aero_guest_call(rdram, ctx, MEM_W(FILTER_SET_PARAMETER, filter), filter, type, value, 0);
}

#endif

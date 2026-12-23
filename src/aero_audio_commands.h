#ifndef AERO_AUDIO_COMMANDS_H
#define AERO_AUDIO_COMMANDS_H

#include "aero_guest_math.h"
#include "aero_guest_sdk.h"

#define AUDIO_ALLOCATE    AERO_ADDR(0x80065B40u, 0x800665D0u)
#define AUDIO_COPY_BYTES  AERO_ADDR(0x80074020u, 0x80074340u)
#define SYNTHESIZER       AERO_GUEST(0x80092E40u, 0x80090D90u)

enum {
    AUDIO_DECODE = 0x01,
    AUDIO_CLEAR = 0x02,
    AUDIO_MIX_ENVELOPE = 0x03,
    AUDIO_LOAD = 0x04,
    AUDIO_RESAMPLE = 0x05,
    AUDIO_SAVE = 0x06,
    AUDIO_SET_BUFFER = 0x08,
    AUDIO_SET_VOLUME = 0x09,
    AUDIO_MOVE = 0x0A,
    AUDIO_LOAD_CODEBOOK = 0x0B,
    AUDIO_MIX = 0x0C,
    AUDIO_INTERLEAVE = 0x0D,
    AUDIO_FILTER = 0x0E,
    AUDIO_SET_LOOP = 0x0F,

    BUFFER_LEFT = 0x440,
    BUFFER_RIGHT = 0x580,
    BUFFER_AUXILIARY_LEFT = 0x6C0,
    BUFFER_AUXILIARY_RIGHT = 0x800,

    FILTER_SOURCE = 0x00,
    FILTER_RENDER = 0x04,
    FILTER_SET = 0x08,
    FILTER_INPUT = 0x0C,
    FILTER_OUTPUT = 0x0E,
    FILTER_TYPE = 0x10,

    FILTER_SET_SOURCE = 1,
    FILTER_ADD_SOURCE = 2,
    FILTER_ADD_UPDATE = 3,
    FILTER_RESET = 4,
    FILTER_SET_WAVE = 5,
    FILTER_SET_OUTPUT = 6,
    FILTER_SET_PITCH = 7,
    FILTER_SET_FIXED_PITCH = 8,
    FILTER_START = 9,

    COMMAND_SIZE = 8,
    RENDER_COMMANDS = 0x10,
};

static inline gpr aero_audio_command(uint8_t* rdram, gpr list, uint32_t type, uint32_t parameter, uint32_t operand) {
    MEM_W(0, list) = (int32_t)(type << 24 | (parameter & 0xFFFFFFu));
    MEM_W(4, list) = (int32_t)operand;
    return ADD32(list, COMMAND_SIZE);
}

static inline uint32_t aero_halves(uint32_t high, uint32_t low) { return high << 16 | (low & 0xFFFFu); }

static inline gpr aero_audio_buffer(uint8_t* rdram, gpr list, uint32_t input, uint32_t output, uint32_t bytes) {
    return aero_audio_command(rdram, list, AUDIO_SET_BUFFER, input & 0xFFFFu, aero_halves(output, bytes));
}

static inline gpr aero_audio_memory_command(uint8_t* rdram, recomp_context* ctx, gpr list, uint32_t type,
                                            uint32_t parameter, gpr owner, int32_t field) {
    MEM_W(0, list) = (int32_t)(type << 24 | (parameter & 0xFFFFFFu));
    const gpr address = MEM_W(field, owner);
    MEM_W(4, list) = (int32_t)aero_guest_result(rdram, ctx, SDK_OS_VIRTUAL_TO_PHYSICAL, address, 0, 0, 0);
    return ADD32(list, COMMAND_SIZE);
}

static inline gpr aero_audio_address_command(uint8_t* rdram, recomp_context* ctx, gpr list, uint32_t type,
                                             uint32_t parameter, gpr address) {
    MEM_W(0, list) = (int32_t)(type << 24 | (parameter & 0xFFFFFFu));
    MEM_W(4, list) = (int32_t)aero_guest_result(rdram, ctx, SDK_OS_VIRTUAL_TO_PHYSICAL, address, 0, 0, 0);
    return ADD32(list, COMMAND_SIZE);
}

static inline gpr aero_audio_allocate(uint8_t* rdram, recomp_context* ctx, gpr heap, int32_t count, int32_t size) {
    MEM_W(0x10, ctx->r29) = size;
    return aero_guest_result(rdram, ctx, AUDIO_ALLOCATE, 0, 0, heap, count);
}

static inline gpr aero_filter_render(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr buffer, int32_t samples,
                                     gpr offset, gpr list) {
    MEM_W(RENDER_COMMANDS, ctx->r29) = (int32_t)list;
    return aero_guest_result(rdram, ctx, MEM_W(FILTER_RENDER, filter), filter, buffer, samples, offset);
}

static inline void aero_filter_set(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr type, gpr value) {
    aero_guest_call(rdram, ctx, MEM_W(FILTER_SET, filter), filter, type, value, 0);
}

#endif

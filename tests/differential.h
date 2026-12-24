#ifndef DIFFERENTIAL_H
#define DIFFERENTIAL_H

#include <limits.h>
#include <stdint.h>

#include "recomp.h"

#undef MEM_W
#undef MEM_H
#undef MEM_B
#undef MEM_HU
#undef MEM_BU
#undef SD

extern uint32_t differential_blocks[];
extern uint32_t differential_generation;
#define DIFFERENTIAL_BLOCK(address) (differential_blocks[((address) & 0x7FFFFFu) / 4] = differential_generation)

uint8_t* differential_memory(uint8_t* rdram, gpr address, unsigned size);

#if ULONG_MAX > UINT32_MAX
#define UNSIGNED_LONG_ADDRESS(address) unsigned long: (address),
#else
#define UNSIGNED_LONG_ADDRESS(address)
#endif
#define SIGN_EXTENDED_ADDRESS(offset, reg) _Generic((reg) + (offset), \
    UNSIGNED_LONG_ADDRESS((reg) + (offset)) \
    int: (reg) + (offset), long: (reg) + (offset), long long: (reg) + (offset), \
    unsigned long long: (reg) + (offset))

#define MEM_W(offset, reg) (*(int32_t*)differential_memory(rdram, SIGN_EXTENDED_ADDRESS(offset, reg), 4))
#define MEM_H(offset, reg) (*(int16_t*)differential_memory(rdram, SIGN_EXTENDED_ADDRESS(offset, reg), 2))
#define MEM_B(offset, reg) (*(int8_t*)differential_memory(rdram, SIGN_EXTENDED_ADDRESS(offset, reg), 1))
#define MEM_HU(offset, reg) (*(uint16_t*)differential_memory(rdram, SIGN_EXTENDED_ADDRESS(offset, reg), 2))
#define MEM_BU(offset, reg) (*(uint8_t*)differential_memory(rdram, SIGN_EXTENDED_ADDRESS(offset, reg), 1))
#define SD(val, offset, reg) { \
    const gpr stored = (gpr)(val); \
    MEM_W((offset) + 4, reg) = (int32_t)stored; \
    MEM_W(offset, reg) = (int32_t)(stored >> 32); \
}

static inline gpr differential_load_doubleword(uint8_t* rdram, gpr address) {
    const uint64_t high = (uint32_t)MEM_W(0, address);
    return high << 32 | (uint32_t)MEM_W(4, address);
}
static inline gpr differential_lwl(uint8_t* rdram, gpr initial, gpr address) {
    const unsigned shift = (address & 3) * 8;
    const uint32_t kept = (uint32_t)initial & ~(0xFFFFFFFFu << shift);
    return (gpr)(int32_t)(kept | (uint32_t)MEM_W(0, address & ~(gpr)3) << shift);
}
static inline gpr differential_lwr(uint8_t* rdram, gpr initial, gpr address) {
    const unsigned shift = 24 - (address & 3) * 8;
    const uint32_t kept = (uint32_t)initial & ~(0xFFFFFFFFu >> shift);
    return (gpr)(int32_t)(kept | (uint32_t)MEM_W(0, address & ~(gpr)3) >> shift);
}
static inline void differential_swl(uint8_t* rdram, gpr address, gpr value) {
    const unsigned shift = (address & 3) * 8;
    const uint32_t kept = (uint32_t)MEM_W(0, address & ~(gpr)3) & ~(0xFFFFFFFFu >> shift);
    MEM_W(0, address & ~(gpr)3) = (int32_t)(kept | (uint32_t)value >> shift);
}
static inline void differential_swr(uint8_t* rdram, gpr address, gpr value) {
    const unsigned shift = 24 - (address & 3) * 8;
    const uint32_t kept = (uint32_t)MEM_W(0, address & ~(gpr)3) & ~(0xFFFFFFFFu << shift);
    MEM_W(0, address & ~(gpr)3) = (int32_t)(kept | (uint32_t)value << shift);
}

#undef LD
#define LD(offset, reg) differential_load_doubleword(rdram, SIGN_EXTENDED_ADDRESS(offset, reg))
#define do_lwl(rdram, initial, offset, reg) differential_lwl(rdram, initial, SIGN_EXTENDED_ADDRESS(offset, reg))
#define do_lwr(rdram, initial, offset, reg) differential_lwr(rdram, initial, SIGN_EXTENDED_ADDRESS(offset, reg))
#define do_swl(rdram, offset, reg, value) differential_swl(rdram, SIGN_EXTENDED_ADDRESS(offset, reg), value)
#define do_swr(rdram, offset, reg, value) differential_swr(rdram, SIGN_EXTENDED_ADDRESS(offset, reg), value)

enum {
    DIFF_ARGUMENTS = 0x0F, DIFF_F12 = 0x10, DIFF_F14 = 0x20,
    DIFF_RETURNS_V0 = 0x40, DIFF_RETURNS_F0 = 0x80,
};

typedef struct {
    uint32_t address;
    const char* name;
    recomp_func_t* call;
    recomp_func_t* rom;
    recomp_func_t* native;
    uint8_t flags;
    uint8_t stack_words;
    unsigned size;
    const int32_t* literals;
    unsigned literal_count;
    const uint32_t* blocks;
    unsigned block_count;
} DifferentialFunction;

extern const DifferentialFunction k_functions[];
extern const unsigned k_function_count;
extern const uint32_t k_float_literals[];
extern const unsigned k_float_literal_count;

void differential_call(uint8_t* rdram, recomp_context* ctx, unsigned index);

#endif

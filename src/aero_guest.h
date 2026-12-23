#ifndef AERO_GUEST_H
#define AERO_GUEST_H

#include <stdint.h>
#include <string.h>

#include "aero_region.h"
#include "recomp.h"

#define AERO_GUEST(us, jp) ((gpr)(int32_t)AERO_ADDR(us, jp))
#define AERO_CALL(us, jp) LOOKUP_FUNC(AERO_ADDR(us, jp))(rdram, ctx)

static inline void aero_guest_call(uint8_t* rdram, recomp_context* ctx, uint32_t function,
                                   gpr a0, gpr a1, gpr a2, gpr a3) {
    ctx->r4 = a0;
    ctx->r5 = a1;
    ctx->r6 = a2;
    ctx->r7 = a3;
    LOOKUP_FUNC(function)(rdram, ctx);
}

static inline void aero_guest_emit(uint8_t* rdram, gpr holder, uint32_t w0, uint32_t w1) {
    const gpr command = MEM_W(0, holder);
    MEM_W(0, holder) = (int32_t)ADD32(command, 8);
    MEM_W(4, command) = (int32_t)w1;
    MEM_W(0, command) = (int32_t)w0;
}

static inline gpr aero_guest_write_command(uint8_t* rdram, gpr command, uint32_t w0, uint32_t w1) {
    MEM_W(0, command) = (int32_t)w0;
    MEM_W(4, command) = (int32_t)w1;
    return ADD32(command, 8);
}

static inline float aero_guest_load_f32(uint8_t* rdram, gpr base, int32_t offset) {
    const int32_t bits = MEM_W(offset, base);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static inline double aero_guest_load_f64(uint8_t* rdram, gpr base, int32_t offset) {
    const uint64_t bits = ((uint64_t)(uint32_t)MEM_W(offset, base) << 32) |
                          (uint32_t)MEM_W(offset + 4, base);
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static inline void aero_guest_store_f32(uint8_t* rdram, gpr base, int32_t offset, float value) {
    int32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    MEM_W(offset, base) = bits;
}

#endif

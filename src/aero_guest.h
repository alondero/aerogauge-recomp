#ifndef AERO_GUEST_H
#define AERO_GUEST_H

#include <stdint.h>
#include <string.h>

#include "aero_car_layout.h"
#include "aero_guest_assets.h"
#include "aero_guest_functions.h"
#include "aero_guest_globals.h"
#include "aero_race_layout.h"
#include "aero_render_layout.h"
#include "aero_region.h"
#include "recomp.h"

#define KSEG0_TO_PHYSICAL (1u << 31)

#define AERO_CALL(name) LOOKUP_FUNC(AERO_ENTRY(name))(rdram, ctx)


#define GLOBAL_W(name)  MEM_W(0, name)
#define GLOBAL_H(name)  MEM_H(0, name)
#define GLOBAL_HU(name) MEM_HU(0, name)
#define GLOBAL_B(name)  MEM_B(0, name)
#define GLOBAL_BU(name) MEM_BU(0, name)

#define POINTEE_W(pointer)  MEM_W(0, pointer)
#define POINTEE_H(pointer)  MEM_H(0, pointer)
#define POINTEE_HU(pointer) MEM_HU(0, pointer)
#define POINTEE_B(pointer)  MEM_B(0, pointer)
#define POINTEE_BU(pointer) MEM_BU(0, pointer)

#define ELEMENT_W(array, index)  MEM_W((index) * 4, array)
#define ELEMENT_H(array, index)  MEM_H((index) * 2, array)
#define ELEMENT_HU(array, index) MEM_HU((index) * 2, array)
#define ELEMENT_B(array, index)  MEM_B(index, array)
#define ELEMENT_BU(array, index) MEM_BU(index, array)

#define GLOBAL_F32(name)                       aero_guest_load_f32(rdram, name, 0)
#define POINTEE_F32(pointer)                   aero_guest_load_f32(rdram, pointer, 0)
#define ELEMENT_F32(array, index)              aero_guest_load_f32(rdram, array, (index) * 4)
#define STORE_GLOBAL_F32(name, value)          aero_guest_store_f32(rdram, name, 0, value)
#define STORE_POINTEE_F32(pointer, value)      aero_guest_store_f32(rdram, pointer, 0, value)
#define STORE_ELEMENT_F32(array, index, value) aero_guest_store_f32(rdram, array, (index) * 4, value)

#define ELEMENT_ADDRESS_W(array, index) ADD32(array, (index) * 4)
#define ELEMENT_ADDRESS_H(array, index) ADD32(array, (index) * 2)
#define ELEMENT_ADDRESS_B(array, index) ADD32(array, index)

#define STACK_ARGUMENT(index)      ((index) * 4)
#define STACK_ARGUMENT_HALF(index) ((index) * 4 + 2)
#define STACK_ARGUMENT_BYTE(index) ((index) * 4 + 3)

#define FIELD_ELEMENT_W(field, index) ((field) + (index) * 4)
#define FIELD_ELEMENT_H(field, index) ((field) + (index) * 2)

enum { WORD_SIZE = 4, HALF_SIZE = 2 };
enum { DISPLAY_COMMAND_ARGUMENT = 4, DISPLAY_COMMAND_SIZE = 8, U64_LOW = 4 };

static inline void aero_guest_call(uint8_t* rdram, recomp_context* ctx, uint32_t function,
                                   gpr a0, gpr a1, gpr a2, gpr a3) {
    ctx->r4 = a0;
    ctx->r5 = a1;
    ctx->r6 = a2;
    ctx->r7 = a3;
    LOOKUP_FUNC(function)(rdram, ctx);
}

static inline void aero_guest_emit(uint8_t* rdram, gpr holder, uint32_t w0, uint32_t w1) {
    const gpr command = POINTEE_W(holder);
    POINTEE_W(holder) = (int32_t)ADD32(command, DISPLAY_COMMAND_SIZE);
    MEM_W(DISPLAY_COMMAND_ARGUMENT, command) = (int32_t)w1;
    POINTEE_W(command) = (int32_t)w0;
}

static inline gpr aero_guest_write_command(uint8_t* rdram, gpr command, uint32_t w0, uint32_t w1) {
    POINTEE_W(command) = (int32_t)w0;
    MEM_W(DISPLAY_COMMAND_ARGUMENT, command) = (int32_t)w1;
    return ADD32(command, DISPLAY_COMMAND_SIZE);
}

static inline float aero_guest_load_f32(uint8_t* rdram, gpr base, int32_t offset) {
    const int32_t bits = MEM_W(offset, base);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static inline double aero_guest_load_f64(uint8_t* rdram, gpr base, int32_t offset) {
    const uint64_t bits = ((uint64_t)(uint32_t)MEM_W(offset, base) << 32) |
                          (uint32_t)MEM_W(offset + U64_LOW, base);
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

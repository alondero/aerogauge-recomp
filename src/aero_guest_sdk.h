#ifndef AERO_GUEST_SDK_H
#define AERO_GUEST_SDK_H

#include "aero_guest.h"

enum { OS_MESG_NOBLOCK = 0, OS_MESG_BLOCK = 1, OS_EVENT_SI = 5, OS_IM_NONE = 1 };

static inline gpr aero_guest_enter(recomp_context* ctx, int32_t frame_size) {
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -frame_size);
    return caller_stack;
}

static inline gpr aero_guest_result(uint8_t* rdram, recomp_context* ctx, uint32_t function,
                                    gpr a0, gpr a1, gpr a2, gpr a3) {
    aero_guest_call(rdram, ctx, function, a0, a1, a2, a3);
    return ctx->r2;
}

#endif

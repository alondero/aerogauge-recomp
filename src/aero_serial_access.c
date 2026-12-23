#include "aero_guest_sdk.h"

#define SERIAL_READY    AERO_GUEST(0x80094B80u, 0x800926C0u)
#define SERIAL_MESSAGES AERO_GUEST(0x801AD2F0u, 0x801AA0D0u)
#define SERIAL_QUEUE    AERO_GUEST(0x801AD2F8u, 0x801AA0D8u)

static void release_serial(uint8_t* rdram, recomp_context* ctx) {
    aero_guest_call(rdram, ctx, SDK_OS_SEND_MESG, SERIAL_QUEUE, 0, OS_MESG_NOBLOCK, 0);
}

static void create_serial_lock(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(0, SERIAL_READY) = 1;
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, SERIAL_QUEUE, SERIAL_MESSAGES, 1, 0);
    release_serial(rdram, ctx);
}

static void acquire_serial(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20, MESSAGE = 0x1C };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (MEM_W(0, SERIAL_READY) == 0) create_serial_lock(rdram, ctx);
    aero_guest_call(rdram, ctx, SDK_OS_RECV_MESG, SERIAL_QUEUE, ADD32(ctx->r29, MESSAGE), OS_MESG_BLOCK, 0);
    ctx->r29 = caller_stack;
}

void aero_create_serial_lock(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    create_serial_lock(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_acquire_serial(uint8_t* rdram, recomp_context* ctx) { acquire_serial(rdram, ctx); }

void aero_release_serial(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    release_serial(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_limit_controllers(uint8_t* rdram, recomp_context* ctx) {
    enum { LAST_COMMAND = 0, CONTROLLER_COUNT = 1, NO_COMMAND = 0xFE, MAX_CONTROLLERS = 4 };
    const gpr serial_state = AERO_GUEST(0x801AABD0u, 0x801A7BF0u);
    const uint8_t count = (uint8_t)ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    acquire_serial(rdram, ctx);
    MEM_B(CONTROLLER_COUNT, serial_state) = (int8_t)(count > MAX_CONTROLLERS ? MAX_CONTROLLERS : count);
    MEM_B(LAST_COMMAND, serial_state) = (int8_t)NO_COMMAND;
    release_serial(rdram, ctx);
    ctx->r2 = 0;
    ctx->r29 = caller_stack;
}

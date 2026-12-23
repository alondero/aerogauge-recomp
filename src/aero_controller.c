#include "aero_guest_sdk.h"

#define SI_EVENT_MESSAGE   AERO_GUEST(0x8010CA70u, 0x80109B60u)
#define PAD_STATUS         AERO_GUEST(0x8010CA90u, 0x80109B80u)
#define PAD_READINGS       AERO_GUEST(0x8010CA98u, 0x80109B88u)
#define PLAYER_PADS        AERO_GUEST(0x8010CAB0u, 0x80109BA0u)
#define CONNECTED_PORTS    AERO_GUEST(0x80081FD0u, 0x80081D60u)
#define PLAYER_PORTS       AERO_GUEST(0x80081FD4u, 0x80081D64u)
#define DEBUG_START_HELD   AERO_GUEST(0x8019F002u, 0x8019C002u)
#define SDK_OS_CONT_SET_CH AERO_ADDR(0x8006AE70u, 0x8006B900u)
#define SDK_OS_PFS_INIT    AERO_ADDR(0x8006B440u, 0x8006C310u)
#define FILTER_PAD         AERO_ADDR(0x80009494u, 0x80009A1Cu)
#define BIND_SI_EVENT      AERO_ADDR(0x80009298u, 0x80009800u)

enum {
    PORT_COUNT = 4,
    PLAYER_PORT_COUNT = 2,
    PLAYER_PAD_LIMIT = 3,
    STICK_DEAD_ZONE = 7,
    START_BUTTON = 0x1000,

    READING_SIZE = 6,
    READING_BUTTONS = 0,
    READING_STICK_X = 2,
    READING_STICK_Y = 3,
    READING_ERROR = 4,

    PLAYER_PAD_SIZE = 8,
    PAD_STICK_X = 0,
    PAD_STICK_Y = 1,
    PAD_HELD = 2,
    PAD_PRESSED = 4,
    PAD_PREVIOUS = 6,

    PLAYER_ONE_PRESENT = 1,
    PLAYER_TWO_PRESENT = 2,
};

static int32_t read_ready_port(uint8_t* rdram) {
    return MEM_BU(2, PAD_STATUS);
}

void aero_bind_si_event(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_guest_call(rdram, ctx, SDK_OS_SET_EVENT_MESG, OS_EVENT_SI, ctx->r4, SI_EVENT_MESSAGE, ctx->r7);
    ctx->r29 = caller_stack;
}

static void assign_player_ports(uint8_t* rdram) {
    const int32_t connected = MEM_BU(0, CONNECTED_PORTS);
    for (int32_t port = 0; port < PLAYER_PORT_COUNT; ++port) {
        if ((connected >> port & 1) == 0) continue;
        if (port == 0) MEM_B(0, PLAYER_PORTS) = PLAYER_ONE_PRESENT;
        else MEM_B(0, PLAYER_PORTS) = MEM_BU(0, PLAYER_PORTS) * PLAYER_TWO_PRESENT;
    }
}

void aero_init_controllers(uint8_t* rdram, recomp_context* ctx) {
    enum { QUEUE = 0x24, MESSAGE = 0x20 };
    const gpr si_queue = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    const gpr queue = ADD32(ctx->r29, QUEUE);
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, queue, ADD32(ctx->r29, MESSAGE), 1, 0);
    aero_guest_call(rdram, ctx, SDK_OS_SET_EVENT_MESG, OS_EVENT_SI, queue, 1, 0);
    aero_guest_call(rdram, ctx, SDK_OS_CONT_SET_CH, PLAYER_PORT_COUNT, 0, 0, 0);
    aero_guest_call(rdram, ctx, SDK_OS_CONT_INIT, queue, CONNECTED_PORTS, PAD_STATUS, 0);
    assign_player_ports(rdram);

    gpr start_held = 0;
    if ((read_ready_port(rdram) & 1) != 0) {
        aero_guest_call(rdram, ctx, SDK_OS_CONT_START_READ_DATA, queue, 0, 0, 0);
        aero_guest_call(rdram, ctx, SDK_OS_RECV_MESG, queue, 0, OS_MESG_BLOCK, 0);
        aero_guest_call(rdram, ctx, SDK_OS_CONT_GET_READ_DATA, PAD_READINGS, 0, 0, 0);
        start_held = (MEM_HU(READING_BUTTONS, PAD_READINGS) & START_BUTTON) != 0;
        MEM_H(0, DEBUG_START_HELD) = (int16_t)start_held;
    }
    MEM_H(0, SI_EVENT_MESSAGE) = OS_EVENT_SI;
    aero_guest_call(rdram, ctx, BIND_SI_EVENT, si_queue, 0, 0, 0);
    ctx->r2 = start_held;
    ctx->r29 = caller_stack;
}

void aero_read_controllers(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    aero_guest_call(rdram, ctx, SDK_OS_CONT_GET_READ_DATA, PAD_READINGS, 0, 0, 0);
    int32_t player = 1;
    for (int32_t port = 0; port < PORT_COUNT; ++port) {
        const gpr reading = ADD32(PAD_READINGS, port * READING_SIZE);
        if ((MEM_BU(0, CONNECTED_PORTS) >> port & 1) == 0) continue;
        if (MEM_BU(READING_ERROR, reading) != 0) continue;
        if (player <= PLAYER_PORT_COUNT) {
            const gpr pad = ADD32(PLAYER_PADS, (player - 1) * PLAYER_PAD_SIZE);
            aero_guest_call(rdram, ctx, FILTER_PAD, pad, reading, 0, 0);
        }
        ++player;
    }
    ctx->r29 = caller_stack;
}

static int8_t apply_dead_zone(int8_t raw) {
    if (raw > 0) {
        const int8_t shifted = (int8_t)(raw - STICK_DEAD_ZONE);
        return shifted < 0 ? 0 : shifted;
    }
    const int8_t shifted = (int8_t)(raw + STICK_DEAD_ZONE);
    return shifted > 0 ? 0 : shifted;
}

void aero_filter_pad(uint8_t* rdram, recomp_context* ctx) {
    const gpr pad = ctx->r4;
    const gpr reading = ctx->r5;
    ctx->r2 = 0;
    if (reading == 0) return;
    const uint16_t previous = MEM_HU(PAD_PREVIOUS, pad);
    MEM_H(PAD_HELD, pad) = MEM_HU(READING_BUTTONS, reading);
    MEM_H(PAD_PRESSED, pad) = MEM_HU(READING_BUTTONS, reading) ^ previous;
    MEM_H(PAD_PRESSED, pad) = MEM_HU(PAD_PRESSED, pad) & MEM_HU(READING_BUTTONS, reading);
    MEM_H(PAD_PREVIOUS, pad) = MEM_HU(READING_BUTTONS, reading);
    MEM_B(PAD_STICK_X, pad) = apply_dead_zone(MEM_B(READING_STICK_X, reading));
    MEM_B(PAD_STICK_Y, pad) = apply_dead_zone(MEM_B(READING_STICK_Y, reading));
    ctx->r2 = 1;
}

static int player_pad(int32_t player, gpr* pad) {
    *pad = ADD32(PLAYER_PADS, (uint32_t)player * PLAYER_PAD_SIZE);
    return player < PLAYER_PAD_LIMIT;
}

void aero_pad_stick_x(uint8_t* rdram, recomp_context* ctx) {
    gpr pad;
    ctx->r2 = player_pad((int32_t)ctx->r4, &pad) ? (gpr)(int64_t)MEM_B(PAD_STICK_X, pad) : 0;
}

void aero_pad_stick_y(uint8_t* rdram, recomp_context* ctx) {
    gpr pad;
    ctx->r2 = player_pad((int32_t)ctx->r4, &pad) ? (gpr)(int64_t)MEM_B(PAD_STICK_Y, pad) : 0;
}

void aero_pad_held(uint8_t* rdram, recomp_context* ctx) {
    gpr pad;
    ctx->r2 = player_pad((int32_t)ctx->r4, &pad) ? MEM_HU(PAD_HELD, pad) : 0;
}

void aero_pad_pressed(uint8_t* rdram, recomp_context* ctx) {
    gpr pad;
    ctx->r2 = player_pad((int32_t)ctx->r4, &pad) ? MEM_HU(PAD_PRESSED, pad) : 0;
}

void aero_connected_ports(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = MEM_BU(0, CONNECTED_PORTS);
}

void aero_present_players(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = MEM_BU(0, PLAYER_PORTS);
}

void aero_init_controller_pak(uint8_t* rdram, recomp_context* ctx) {
    enum { QUEUE = 0x48, MESSAGES = 0x34, MESSAGE_COUNT = 5, DRAINED = 0x30 };
    const gpr si_queue = ctx->r4;
    const gpr file_system = ctx->r5;
    const gpr channel = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, 0x60);
    const gpr queue = ADD32(ctx->r29, QUEUE);
    const gpr drained = ADD32(ctx->r29, DRAINED);
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, queue, ADD32(ctx->r29, MESSAGES), MESSAGE_COUNT, 0);
    aero_guest_call(rdram, ctx, SDK_OS_SET_EVENT_MESG, OS_EVENT_SI, queue, 1, 0);
    const gpr status = aero_guest_result(rdram, ctx, SDK_OS_PFS_INIT, queue, file_system, channel, 0);
    while (aero_guest_result(rdram, ctx, SDK_OS_RECV_MESG, queue, drained, OS_MESG_NOBLOCK, 0) == 0) {
        aero_guest_call(rdram, ctx, SDK_OS_SEND_MESG, si_queue, MEM_W(0, drained), OS_MESG_NOBLOCK, 0);
    }
    aero_guest_call(rdram, ctx, BIND_SI_EVENT, si_queue, 0, 0, 0);
    ctx->r2 = status;
    ctx->r29 = caller_stack;
}

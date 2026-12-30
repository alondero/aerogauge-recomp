#include "sdk/sdk_kernel.h"

enum {
    PORT_COUNT = 4,
    PLAYER_PORT_COUNT = 2,
    PLAYER_PAD_LIMIT = 3,
    STICK_DEAD_ZONE = 7,
    BUTTON_START = 0x1000,

    PLAYER_PAD_SIZE = 8,
    PAD_STICK_X = 0,
    PAD_STICK_Y = 1,
    PAD_HELD = 2,
    PAD_PRESSED = 4,
    PAD_PREVIOUS = 6,
};

static int32_t first_port_flags(uint8_t* rdram) { return MEM_BU(CHANNEL_FLAGS, PAD_STATUS); }

void aero_bind_si_event(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osSetEventMesg), OS_EVENT_SI, ctx->r4, SI_EVENT_MESSAGE, ctx->r7);
    ctx->r29 = caller_stack;
}

static void count_present_players(uint8_t* rdram) {
    const int32_t connected = GLOBAL_BU(CONNECTED_PORTS);
    for (int32_t port = 0; port < PLAYER_PORT_COUNT; ++port) {
        if ((connected >> port & 1) == 0) continue;
        if (port == 0) GLOBAL_B(PRESENT_PLAYER_COUNT) = 1;
        else GLOBAL_B(PRESENT_PLAYER_COUNT) = GLOBAL_BU(PRESENT_PLAYER_COUNT) * 2;
    }
}

void aero_init_controllers(uint8_t* rdram, recomp_context* ctx) {
    enum { QUEUE = 0x24, MESSAGE = 0x20 };
    const gpr si_queue = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    const gpr queue = ADD32(ctx->r29, QUEUE);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), queue, ADD32(ctx->r29, MESSAGE), 1, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osSetEventMesg), OS_EVENT_SI, queue, 1, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_limit_controllers), PLAYER_PORT_COUNT, 0, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osContInit), queue, CONNECTED_PORTS, PAD_STATUS, 0);
    count_present_players(rdram);

    gpr start_held = 0;
    if ((first_port_flags(rdram) & CHANNEL_PAK_PRESENT) != 0) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(osContStartReadData), queue, 0, 0, 0);
        aero_guest_call(rdram, ctx, AERO_ENTRY(osRecvMesg), queue, 0, OS_MESG_BLOCK, 0);
        aero_guest_call(rdram, ctx, AERO_ENTRY(osContGetReadData), PAD_READINGS, 0, 0, 0);
        start_held = (MEM_HU(READING_BUTTONS, PAD_READINGS) & BUTTON_START) != 0;
        GLOBAL_H(START_HELD_AT_BOOT) = (int16_t)start_held;
    }
    GLOBAL_H(SI_EVENT_MESSAGE) = MESSAGE_CONTROLLERS;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_bind_si_event), si_queue, 0, 0, 0);
    ctx->r2 = start_held;
    ctx->r29 = caller_stack;
}

void aero_read_controllers(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osContGetReadData), PAD_READINGS, 0, 0, 0);
    int32_t player = 1;
    for (int32_t port = 0; port < PORT_COUNT; ++port) {
        const gpr reading = ADD32(PAD_READINGS, port * READING_SIZE);
        if ((GLOBAL_BU(CONNECTED_PORTS) >> port & 1) == 0) continue;
        if (MEM_BU(READING_ERROR, reading) != 0) continue;
        if (player <= PLAYER_PORT_COUNT) {
            const int32_t player_slot = player - 1;
            const gpr pad = ADD32(PLAYER_PADS, player_slot * PLAYER_PAD_SIZE);
            aero_guest_call(rdram, ctx, AERO_ENTRY(aero_filter_pad), pad, reading, 0, 0);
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
    ctx->r2 = GLOBAL_BU(CONNECTED_PORTS);
}

void aero_present_players(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = GLOBAL_BU(PRESENT_PLAYER_COUNT);
}

void aero_init_controller_pak(uint8_t* rdram, recomp_context* ctx) {
    enum { QUEUE = 0x48, MESSAGES = 0x34, MESSAGE_COUNT = 5, DRAINED = 0x30 };
    const gpr si_queue = ctx->r4;
    const gpr file_system = ctx->r5;
    const gpr channel = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, 0x60);
    const gpr queue = ADD32(ctx->r29, QUEUE);
    const gpr drained = ADD32(ctx->r29, DRAINED);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), queue, ADD32(ctx->r29, MESSAGES), MESSAGE_COUNT, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osSetEventMesg), OS_EVENT_SI, queue, 1, 0);
    const gpr status = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_open_pak), queue, file_system, channel, 0);
    while (aero_guest_result(rdram, ctx, AERO_ENTRY(osRecvMesg), queue, drained, OS_MESG_NOBLOCK, 0) == 0) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(osSendMesg), si_queue, POINTEE_W(drained), OS_MESG_NOBLOCK, 0);
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_bind_si_event), si_queue, 0, 0, 0);
    ctx->r2 = status;
    ctx->r29 = caller_stack;
}

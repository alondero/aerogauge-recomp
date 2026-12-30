#include "sdk_kernel.h"

static gpr start_dma(uint8_t* rdram, recomp_context* ctx, gpr direction, gpr block) {
    return sdk_call_2(rdram, ctx, AERO_ENTRY(aero_start_serial_dma), direction, block);
}

static void wait_for_message(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr target) {
    sdk_call_3(rdram, ctx, AERO_ENTRY(osRecvMesg), queue, target, OS_MESG_BLOCK);
}

static void clear_replies(uint8_t* rdram, gpr block) {
    if (!aero_japan) return;
    for (int32_t i = 0; i < SERIAL_BLOCK_WORDS; ++i) ELEMENT_W(block, i) = PACKET_PADDING;
    MEM_W(SERIAL_BLOCK_STATUS, block) = 0;
}

static uint64_t controller_startup_cycles(uint8_t* rdram, recomp_context* ctx) {
    enum { STARTUP_MICROSECONDS = 500000, STARTUP_CYCLES = 0x0165A0BC };
    return aero_japan ? microseconds_to_cycles(rdram, ctx, STARTUP_MICROSECONDS) : STARTUP_CYCLES;
}

static void wait_for_controllers(uint8_t* rdram, recomp_context* ctx, gpr message) {
    sdk_call(rdram, ctx, AERO_ENTRY(osGetTime));
    const uint64_t now = sdk_wide_result(ctx);
    if (now >= controller_startup_cycles(rdram, ctx)) return;
    const Delay delay = {ADD32(ctx->r29, AERO_BRANCH(0x40, 0x50)), ADD32(ctx->r29, AERO_ADDR(0x28, 0x38)), message};
    sdk_call_3(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), delay.queue, message, 1);
    wait_cycles(rdram, ctx, delay, controller_startup_cycles(rdram, ctx) - now);
    wait_for_message(rdram, ctx, delay.queue, message);
}

static gpr find_controllers(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr present, gpr statuses) {
    enum { LARGEST_COUNT = 4 };
    const gpr message = ADD32(ctx->r29, AERO_BRANCH(0x6C, 0x7C));
    GLOBAL_W(CONTROLLERS_STARTED) = 1;
    wait_for_controllers(rdram, ctx, message);
    GLOBAL_B(SERIAL_CONTROLLER_COUNT) = LARGEST_COUNT;
    sdk_call_1(rdram, ctx, AERO_ENTRY(aero_pack_controller_request), PACKET_STATUS);
    start_dma(rdram, ctx, DEVICE_WRITE, CONTROLLER_SERIAL_BLOCK);
    wait_for_message(rdram, ctx, queue, message);
    const gpr result = start_dma(rdram, ctx, DEVICE_READ, CONTROLLER_SERIAL_BLOCK);
    wait_for_message(rdram, ctx, queue, message);
    sdk_call_2(rdram, ctx, AERO_ENTRY(aero_parse_controllers), present, statuses);
    GLOBAL_B(SERIAL_LAST_COMMAND) = PACKET_STATUS;
    sdk_call(rdram, ctx, AERO_ENTRY(aero_create_serial_lock));
    sdk_call_3(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), EEPROM_QUEUE, EEPROM_MESSAGE, 1);
    return result;
}

void sdk_osContInit(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x70, 0x80));
    const int started = GLOBAL_W(CONTROLLERS_STARTED) != 0;
    ctx->r2 = started ? 0 : find_controllers(rdram, ctx, ctx->r4, ctx->r5, ctx->r6);
    ctx->r29 = caller_stack;
}

void sdk_osContStartReadData(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    sdk_call(rdram, ctx, AERO_ENTRY(aero_acquire_serial));
    if (GLOBAL_BU(SERIAL_LAST_COMMAND) != PACKET_READ_BUTTONS) {
        sdk_call(rdram, ctx, AERO_ENTRY(aero_pack_button_read));
        start_dma(rdram, ctx, DEVICE_WRITE, CONTROLLER_SERIAL_BLOCK);
        wait_for_message(rdram, ctx, queue, 0);
    }
    clear_replies(rdram, CONTROLLER_SERIAL_BLOCK);
    const gpr result = start_dma(rdram, ctx, DEVICE_READ, CONTROLLER_SERIAL_BLOCK);
    GLOBAL_B(SERIAL_LAST_COMMAND) = PACKET_READ_BUTTONS;
    sdk_call(rdram, ctx, AERO_ENTRY(aero_release_serial));
    ctx->r2 = result;
    ctx->r29 = caller_stack;
}

void sdk_osContGetReadData(uint8_t* rdram, recomp_context* ctx) {
    enum { REPLY_BUTTONS = 4, REPLY_STICK_X = 6, REPLY_STICK_Y = 7 };
    for (int32_t i = 0; i < GLOBAL_BU(SERIAL_CONTROLLER_COUNT); ++i) {
        const gpr pad = ADD32(ctx->r4, i * READING_SIZE);
        int8_t reply[PACKET_SIZE];
        for (int32_t byte = 0; byte < PACKET_SIZE; ++byte) {
            reply[byte] = MEM_B(i * PACKET_SIZE + byte, CONTROLLER_SERIAL_BLOCK);
        }
        const uint8_t error = ((uint8_t)reply[PACKET_ERROR] & PACKET_ERROR_BITS) >> 4;
        MEM_B(READING_ERROR, pad) = (int8_t)error;
        if (error != 0) continue;
        MEM_H(READING_BUTTONS, pad) = (int16_t)((uint8_t)reply[REPLY_BUTTONS] << 8 | (uint8_t)reply[REPLY_BUTTONS + 1]);
        MEM_B(READING_STICK_X, pad) = reply[REPLY_STICK_X];
        MEM_B(READING_STICK_Y, pad) = reply[REPLY_STICK_Y];
    }
}

enum {
    EEPROM_NONE = 0,
    EEPROM_SMALL = 1,
    EEPROM_LARGE = 2,
    EEPROM_TYPE_SMALL = 0x8000,
    EEPROM_TYPE_LARGE = 0xC000,
    EEPROM_BUSY = 0x80,
    EEPROM_LAST_SMALL_BLOCK = 0x40,
    EEPROM_BLOCK_SIZE = 8,
    EEPROM_NO_REPLY = 8,
    EEPROM_BAD_ADDRESS = -1,
};

static gpr query_eeprom(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr status) {
    return sdk_call_2(rdram, ctx, AERO_ENTRY(aero_query_eeprom), queue, status);
}

static uint16_t eeprom_type(uint8_t* rdram, gpr status) {
    const uint16_t type = MEM_HU(CHANNEL_TYPE, status);
    return type & (aero_japan ? EEPROM_TYPE_SMALL : EEPROM_TYPE_LARGE);
}

void sdk_osEepromProbe(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x30, 0x20));
    const gpr status = ADD32(ctx->r29, AERO_BRANCH(0x24, 0x18));
    sdk_call(rdram, ctx, AERO_ENTRY(aero_acquire_serial));
    const gpr error = query_eeprom(rdram, ctx, queue, status);
    int32_t found = EEPROM_NONE;
    if (error == 0) {
        const uint16_t type = eeprom_type(rdram, status);
        if (type == EEPROM_TYPE_SMALL) found = EEPROM_SMALL;
        if (type == EEPROM_TYPE_LARGE) found = EEPROM_LARGE;
    }
    sdk_call(rdram, ctx, AERO_ENTRY(aero_release_serial));
    ctx->r2 = found;
    ctx->r29 = caller_stack;
}

typedef struct {
    gpr queue, buffer, status, reply;
    uint8_t address, command;
} EepromAccess;

static gpr refuse_access(uint8_t* rdram, recomp_context* ctx, gpr result) {
    if (!aero_japan) sdk_call(rdram, ctx, AERO_ENTRY(aero_release_serial));
    return result;
}

static gpr check_eeprom(uint8_t* rdram, recomp_context* ctx, const EepromAccess* access) {
    if (aero_japan && access->address > EEPROM_LAST_SMALL_BLOCK) return EEPROM_BAD_ADDRESS;
    sdk_call(rdram, ctx, AERO_ENTRY(aero_acquire_serial));
    gpr error = query_eeprom(rdram, ctx, access->queue, access->status);
    if (!aero_japan && access->command == PACKET_WRITE_EEPROM) {
        error = query_eeprom(rdram, ctx, access->queue, access->status);
    }
    if (error != 0) return refuse_access(rdram, ctx, EEPROM_NO_REPLY);
    const uint16_t reported = MEM_HU(CHANNEL_TYPE, access->status);
    const uint16_t type = aero_japan ? reported : reported & EEPROM_TYPE_LARGE;
    if (type != EEPROM_TYPE_SMALL && (aero_japan || type != EEPROM_TYPE_LARGE)) {
        return refuse_access(rdram, ctx, EEPROM_NO_REPLY);
    }
    if (type == EEPROM_TYPE_SMALL && access->address > EEPROM_LAST_SMALL_BLOCK) {
        return refuse_access(rdram, ctx, EEPROM_BAD_ADDRESS);
    }
    while (MEM_BU(CHANNEL_FLAGS, access->status) & EEPROM_BUSY) query_eeprom(rdram, ctx, access->queue, access->status);
    return 0;
}

static gpr exchange_eeprom_block(uint8_t* rdram, recomp_context* ctx, const EepromAccess* access) {
    enum { REPLY_BYTES = 12, REPLY_ERROR = 1 };
    start_dma(rdram, ctx, DEVICE_WRITE, EEPROM_SERIAL_BLOCK);
    wait_for_message(rdram, ctx, access->queue, 0);
    clear_replies(rdram, EEPROM_SERIAL_BLOCK);
    start_dma(rdram, ctx, DEVICE_READ, EEPROM_SERIAL_BLOCK);
    GLOBAL_B(SERIAL_LAST_COMMAND) = (int8_t)access->command;
    wait_for_message(rdram, ctx, access->queue, 0);
    for (int32_t i = 0; i < REPLY_BYTES; ++i) {
        MEM_B(i, access->reply) = MEM_B(EEPROM_SKIPPED_CHANNELS + i, EEPROM_SERIAL_BLOCK);
    }
    return (MEM_BU(REPLY_ERROR, access->reply) & PACKET_ERROR_BITS) >> 4;
}

static gpr read_eeprom(uint8_t* rdram, recomp_context* ctx, const EepromAccess* access) {
    enum { REPLY_DATA = 4 };
    const gpr refused = check_eeprom(rdram, ctx, access);
    if (refused != 0) return refused;
    sdk_call_1(rdram, ctx, AERO_ENTRY(aero_pack_eeprom_read), access->address);
    const gpr error = exchange_eeprom_block(rdram, ctx, access);
    for (int32_t i = 0; error == 0 && i < EEPROM_BLOCK_SIZE; ++i) {
        MEM_B(i, access->buffer) = MEM_B(REPLY_DATA + i, access->reply);
    }
    sdk_call(rdram, ctx, AERO_ENTRY(aero_release_serial));
    return error;
}

static gpr write_eeprom(uint8_t* rdram, recomp_context* ctx, const EepromAccess* access) {
    const gpr refused = check_eeprom(rdram, ctx, access);
    if (refused != 0) return refused;
    sdk_call_2(rdram, ctx, AERO_ENTRY(aero_pack_eeprom_write), access->address, access->buffer);
    const gpr error = exchange_eeprom_block(rdram, ctx, access);
    sdk_call(rdram, ctx, AERO_ENTRY(aero_release_serial));
    return error;
}

void sdk_osEepromRead(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x48, 0x38));
    const EepromAccess access = {ctx->r4, ctx->r6, ADD32(ctx->r29, AERO_BRANCH(0x34, 0x28)),
                                 ADD32(ctx->r29, AERO_BRANCH(0x28, 0x1C)), (uint8_t)ctx->r5, PACKET_READ_EEPROM};
    ctx->r2 = read_eeprom(rdram, ctx, &access);
    ctx->r29 = caller_stack;
}

void sdk_osEepromWrite(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x48, 0x38));
    const EepromAccess access = {ctx->r4, ctx->r6, ADD32(ctx->r29, AERO_BRANCH(0x28, 0x1C)),
                                 ADD32(ctx->r29, AERO_BRANCH(0x2C, 0x20)), (uint8_t)ctx->r5, PACKET_WRITE_EEPROM};
    ctx->r2 = write_eeprom(rdram, ctx, &access);
    ctx->r29 = caller_stack;
}

static void wait_between_blocks(uint8_t* rdram, recomp_context* ctx) {
    enum { BLOCK_MICROSECONDS = 12000, BLOCK_CYCLES = 0x89544 };
    const uint64_t cycles = aero_japan ? microseconds_to_cycles(rdram, ctx, BLOCK_MICROSECONDS) : BLOCK_CYCLES;
    wait_cycles(rdram, ctx, (Delay){EEPROM_TIMER, EEPROM_QUEUE, EEPROM_MESSAGE}, cycles);
    wait_for_message(rdram, ctx, EEPROM_QUEUE, 0);
}

typedef struct {
    uint32_t function;
    int waits;
} BlockTransfer;

static gpr transfer_blocks(uint8_t* rdram, recomp_context* ctx, BlockTransfer transfer) {
    const gpr queue = ctx->r4;
    uint8_t address = (uint8_t)ctx->r5;
    gpr buffer = ctx->r6;
    int32_t remaining = (int32_t)ctx->r7;
    if (aero_japan && address > EEPROM_LAST_SMALL_BLOCK) return EEPROM_BAD_ADDRESS;
    while (remaining > 0) {
        const gpr error = sdk_call_3(rdram, ctx, transfer.function, queue, address, buffer);
        if (error != 0) return error;
        remaining -= EEPROM_BLOCK_SIZE;
        ++address;
        buffer = ADD32(buffer, EEPROM_BLOCK_SIZE);
        if (transfer.waits) wait_between_blocks(rdram, ctx);
    }
    return 0;
}

void sdk_osEepromLongRead(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x20, 0x40));
    ctx->r2 = transfer_blocks(rdram, ctx, (BlockTransfer){AERO_ENTRY(osEepromRead), aero_japan});
    ctx->r29 = caller_stack;
}

void sdk_osEepromLongWrite(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x30, 0x40));
    ctx->r2 = transfer_blocks(rdram, ctx, (BlockTransfer){AERO_ENTRY(osEepromWrite), 1});
    ctx->r29 = caller_stack;
}

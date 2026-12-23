#include "sdk_kernel.h"

#define START_SERIAL_DMA    AERO_ADDR(0x80074240u, 0x80074560u)
#define ACQUIRE_SERIAL      AERO_ADDR(0x800740F0u, 0x80074410u)
#define RELEASE_SERIAL      AERO_ADDR(0x80074134u, 0x80074454u)
#define CREATE_SERIAL_LOCK  AERO_ADDR(0x800740A0u, 0x800743C0u)
#define PACK_CONTROLLERS    AERO_ADDR(0x8006B120u, 0x8006BC38u)
#define PARSE_CONTROLLERS   AERO_ADDR(0x8006B050u, 0x8006BB68u)
#define PACK_BUTTONS        AERO_ADDR(0x8006B354u, 0x8006BE9Cu)
#define QUERY_EEPROM        AERO_ADDR(0x800778B8u, 0x8007860Cu)
#define PACK_EEPROM_READ    AERO_ADDR(0x8006E0FCu, 0x8006ECD0u)
#define PACK_EEPROM_WRITE   AERO_ADDR(0x800777ACu, 0x80078500u)

#define SDK_STARTED         AERO_GUEST(0x80092E60u, 0x80090DB0u)
#define CONTROLLER_BLOCK    AERO_GUEST(0x801AAB90u, 0x801A7BB0u)
#define LAST_COMMAND        AERO_GUEST(0x801AABD0u, 0x801A7BF0u)
#define CONTROLLER_COUNT    AERO_GUEST(0x801AABD1u, 0x801A7BF1u)
#define EEPROM_TIMER        AERO_GUEST(0x801AABD8u, 0x801A7BF8u)
#define EEPROM_QUEUE        AERO_GUEST(0x801AABF8u, 0x801A7C18u)
#define EEPROM_MESSAGE      AERO_GUEST(0x801AAC10u, 0x801A7C30u)
#define EEPROM_BLOCK        AERO_GUEST(0x801AAC30u, 0x801A7C60u)

enum {
    FROM_SERIAL = 0,
    TO_SERIAL = 1,
    BLOCK_WORDS = 16,
    LAST_WORD = 0x3C,
    PADDING = 0xFF,

    COMMAND_STATUS = 0,
    COMMAND_READ_BUTTONS = 1,
    COMMAND_READ_EEPROM = 4,
    COMMAND_WRITE_EEPROM = 5,
    ERROR_BITS = 0xC0,
};

static gpr start_dma(uint8_t* rdram, recomp_context* ctx, gpr direction, gpr block) {
    return sdk_call_2(rdram, ctx, START_SERIAL_DMA, direction, block);
}

static void wait_for_message(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr target) {
    sdk_call_3(rdram, ctx, SDK_OS_RECV_MESG, queue, target, OS_MESG_BLOCK);
}

static void clear_replies(uint8_t* rdram, gpr block) {
    if (!aero_japan) return;
    for (int32_t i = 0; i < BLOCK_WORDS; ++i) MEM_W(i * 4, block) = PADDING;
    MEM_W(LAST_WORD, block) = 0;
}

static uint64_t controller_startup_cycles(uint8_t* rdram, recomp_context* ctx) {
    enum { STARTUP_MICROSECONDS = 500000, STARTUP_CYCLES = 0x0165A0BC };
    return aero_japan ? microseconds_to_cycles(rdram, ctx, STARTUP_MICROSECONDS) : STARTUP_CYCLES;
}

static void wait_for_controllers(uint8_t* rdram, recomp_context* ctx, gpr message) {
    sdk_call(rdram, ctx, SDK_OS_GET_TIME);
    const uint64_t now = sdk_wide_result(ctx);
    if (now >= controller_startup_cycles(rdram, ctx)) return;
    const Delay delay = {ADD32(ctx->r29, AERO_ADDR(0x40, 0x50)), ADD32(ctx->r29, AERO_ADDR(0x28, 0x38)), message};
    sdk_call_3(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, delay.queue, message, 1);
    wait_cycles(rdram, ctx, delay, controller_startup_cycles(rdram, ctx) - now);
    wait_for_message(rdram, ctx, delay.queue, message);
}

static gpr find_controllers(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr present, gpr statuses) {
    enum { LARGEST_COUNT = 4 };
    const gpr message = ADD32(ctx->r29, AERO_ADDR(0x6C, 0x7C));
    MEM_W(0, SDK_STARTED) = 1;
    wait_for_controllers(rdram, ctx, message);
    MEM_B(0, CONTROLLER_COUNT) = LARGEST_COUNT;
    sdk_call_1(rdram, ctx, PACK_CONTROLLERS, COMMAND_STATUS);
    start_dma(rdram, ctx, TO_SERIAL, CONTROLLER_BLOCK);
    wait_for_message(rdram, ctx, queue, message);
    const gpr result = start_dma(rdram, ctx, FROM_SERIAL, CONTROLLER_BLOCK);
    wait_for_message(rdram, ctx, queue, message);
    sdk_call_2(rdram, ctx, PARSE_CONTROLLERS, present, statuses);
    MEM_B(0, LAST_COMMAND) = COMMAND_STATUS;
    sdk_call(rdram, ctx, CREATE_SERIAL_LOCK);
    sdk_call_3(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, EEPROM_QUEUE, EEPROM_MESSAGE, 1);
    return result;
}

void sdk_osContInit(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x70, 0x80));
    const int started = MEM_W(0, SDK_STARTED) != 0;
    ctx->r2 = started ? 0 : find_controllers(rdram, ctx, ctx->r4, ctx->r5, ctx->r6);
    ctx->r29 = caller_stack;
}

void sdk_osContStartReadData(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    sdk_call(rdram, ctx, ACQUIRE_SERIAL);
    if (MEM_BU(0, LAST_COMMAND) != COMMAND_READ_BUTTONS) {
        sdk_call(rdram, ctx, PACK_BUTTONS);
        start_dma(rdram, ctx, TO_SERIAL, CONTROLLER_BLOCK);
        wait_for_message(rdram, ctx, queue, 0);
    }
    clear_replies(rdram, CONTROLLER_BLOCK);
    const gpr result = start_dma(rdram, ctx, FROM_SERIAL, CONTROLLER_BLOCK);
    MEM_B(0, LAST_COMMAND) = COMMAND_READ_BUTTONS;
    sdk_call(rdram, ctx, RELEASE_SERIAL);
    ctx->r2 = result;
    ctx->r29 = caller_stack;
}

void sdk_osContGetReadData(uint8_t* rdram, recomp_context* ctx) {
    enum {
        REPLY_SIZE = 8, REPLY_ERROR = 2, REPLY_BUTTONS = 4, REPLY_STICK_X = 6, REPLY_STICK_Y = 7,
        PAD_SIZE = 6, PAD_BUTTONS = 0, PAD_STICK_X = 2, PAD_STICK_Y = 3, PAD_ERROR = 4,
    };
    for (int32_t i = 0; i < MEM_BU(0, CONTROLLER_COUNT); ++i) {
        const gpr pad = ADD32(ctx->r4, i * PAD_SIZE);
        int8_t reply[REPLY_SIZE];
        for (int32_t byte = 0; byte < REPLY_SIZE; ++byte) reply[byte] = MEM_B(i * REPLY_SIZE + byte, CONTROLLER_BLOCK);
        const uint8_t error = ((uint8_t)reply[REPLY_ERROR] & ERROR_BITS) >> 4;
        MEM_B(PAD_ERROR, pad) = (int8_t)error;
        if (error != 0) continue;
        MEM_H(PAD_BUTTONS, pad) = (int16_t)((uint8_t)reply[REPLY_BUTTONS] << 8 | (uint8_t)reply[REPLY_BUTTONS + 1]);
        MEM_B(PAD_STICK_X, pad) = reply[REPLY_STICK_X];
        MEM_B(PAD_STICK_Y, pad) = reply[REPLY_STICK_Y];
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

    STATUS_TYPE = 0,
    STATUS_FLAGS = 2,
};

static gpr query_eeprom(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr status) {
    return sdk_call_2(rdram, ctx, QUERY_EEPROM, queue, status);
}

static uint16_t eeprom_type(uint8_t* rdram, gpr status) {
    const uint16_t type = MEM_HU(STATUS_TYPE, status);
    return type & (aero_japan ? EEPROM_TYPE_SMALL : EEPROM_TYPE_LARGE);
}

void sdk_osEepromProbe(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x30, 0x20));
    const gpr status = ADD32(ctx->r29, AERO_ADDR(0x24, 0x18));
    sdk_call(rdram, ctx, ACQUIRE_SERIAL);
    const gpr error = query_eeprom(rdram, ctx, queue, status);
    int32_t found = EEPROM_NONE;
    if (error == 0) {
        const uint16_t type = eeprom_type(rdram, status);
        if (type == EEPROM_TYPE_SMALL) found = EEPROM_SMALL;
        if (type == EEPROM_TYPE_LARGE) found = EEPROM_LARGE;
    }
    sdk_call(rdram, ctx, RELEASE_SERIAL);
    ctx->r2 = found;
    ctx->r29 = caller_stack;
}

typedef struct {
    gpr queue, buffer, status, reply;
    uint8_t address, command;
} EepromAccess;

static gpr refuse_access(uint8_t* rdram, recomp_context* ctx, gpr result) {
    if (!aero_japan) sdk_call(rdram, ctx, RELEASE_SERIAL);
    return result;
}

static gpr check_eeprom(uint8_t* rdram, recomp_context* ctx, const EepromAccess* access) {
    if (aero_japan && access->address > EEPROM_LAST_SMALL_BLOCK) return EEPROM_BAD_ADDRESS;
    sdk_call(rdram, ctx, ACQUIRE_SERIAL);
    gpr error = query_eeprom(rdram, ctx, access->queue, access->status);
    if (!aero_japan && access->command == COMMAND_WRITE_EEPROM) {
        error = query_eeprom(rdram, ctx, access->queue, access->status);
    }
    if (error != 0) return refuse_access(rdram, ctx, EEPROM_NO_REPLY);
    const uint16_t reported = MEM_HU(STATUS_TYPE, access->status);
    const uint16_t type = aero_japan ? reported : reported & EEPROM_TYPE_LARGE;
    if (type != EEPROM_TYPE_SMALL && (aero_japan || type != EEPROM_TYPE_LARGE)) {
        return refuse_access(rdram, ctx, EEPROM_NO_REPLY);
    }
    if (type == EEPROM_TYPE_SMALL && access->address > EEPROM_LAST_SMALL_BLOCK) {
        return refuse_access(rdram, ctx, EEPROM_BAD_ADDRESS);
    }
    while (MEM_BU(STATUS_FLAGS, access->status) & EEPROM_BUSY) query_eeprom(rdram, ctx, access->queue, access->status);
    return 0;
}

static gpr exchange_eeprom_block(uint8_t* rdram, recomp_context* ctx, const EepromAccess* access) {
    enum { SKIPPED = 4, REPLY_BYTES = 12, REPLY_ERROR = 1 };
    start_dma(rdram, ctx, TO_SERIAL, EEPROM_BLOCK);
    wait_for_message(rdram, ctx, access->queue, 0);
    clear_replies(rdram, EEPROM_BLOCK);
    start_dma(rdram, ctx, FROM_SERIAL, EEPROM_BLOCK);
    MEM_B(0, LAST_COMMAND) = (int8_t)access->command;
    wait_for_message(rdram, ctx, access->queue, 0);
    for (int32_t i = 0; i < REPLY_BYTES; ++i) MEM_B(i, access->reply) = MEM_B(SKIPPED + i, EEPROM_BLOCK);
    return (MEM_BU(REPLY_ERROR, access->reply) & ERROR_BITS) >> 4;
}

static gpr read_eeprom(uint8_t* rdram, recomp_context* ctx, const EepromAccess* access) {
    enum { REPLY_DATA = 4 };
    const gpr refused = check_eeprom(rdram, ctx, access);
    if (refused != 0) return refused;
    sdk_call_1(rdram, ctx, PACK_EEPROM_READ, access->address);
    const gpr error = exchange_eeprom_block(rdram, ctx, access);
    for (int32_t i = 0; error == 0 && i < EEPROM_BLOCK_SIZE; ++i) {
        MEM_B(i, access->buffer) = MEM_B(REPLY_DATA + i, access->reply);
    }
    sdk_call(rdram, ctx, RELEASE_SERIAL);
    return error;
}

static gpr write_eeprom(uint8_t* rdram, recomp_context* ctx, const EepromAccess* access) {
    const gpr refused = check_eeprom(rdram, ctx, access);
    if (refused != 0) return refused;
    sdk_call_2(rdram, ctx, PACK_EEPROM_WRITE, access->address, access->buffer);
    const gpr error = exchange_eeprom_block(rdram, ctx, access);
    sdk_call(rdram, ctx, RELEASE_SERIAL);
    return error;
}

void sdk_osEepromRead(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x48, 0x38));
    const EepromAccess access = {ctx->r4, ctx->r6, ADD32(ctx->r29, AERO_ADDR(0x34, 0x28)),
                                 ADD32(ctx->r29, AERO_ADDR(0x28, 0x1C)), (uint8_t)ctx->r5, COMMAND_READ_EEPROM};
    ctx->r2 = read_eeprom(rdram, ctx, &access);
    ctx->r29 = caller_stack;
}

void sdk_osEepromWrite(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x48, 0x38));
    const EepromAccess access = {ctx->r4, ctx->r6, ADD32(ctx->r29, AERO_ADDR(0x28, 0x1C)),
                                 ADD32(ctx->r29, AERO_ADDR(0x2C, 0x20)), (uint8_t)ctx->r5, COMMAND_WRITE_EEPROM};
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
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x20, 0x40));
    ctx->r2 = transfer_blocks(rdram, ctx, (BlockTransfer){SDK_OS_EEPROM_READ, aero_japan});
    ctx->r29 = caller_stack;
}

void sdk_osEepromLongWrite(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x30, 0x40));
    ctx->r2 = transfer_blocks(rdram, ctx, (BlockTransfer){SDK_OS_EEPROM_WRITE, 1});
    ctx->r29 = caller_stack;
}

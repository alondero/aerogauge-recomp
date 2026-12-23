#include "sdk_kernel.h"

#define START_SERIAL_DMA    AERO_ADDR(0x80074240u, 0x80074560u)
#define ACQUIRE_SERIAL      AERO_ADDR(0x800740F0u, 0x80074410u)
#define RELEASE_SERIAL      AERO_ADDR(0x80074134u, 0x80074454u)
#define PACK_CHANNEL_STATUS  0x800743D4u
#define PARSE_CHANNEL_STATUS 0x80074494u
#define PACK_PAK_REQUEST    AERO_ADDR(0x80077C80u, 0x800761D4u)
#define PARSE_PAK_STATUS    AERO_ADDR(0x80077D50u, 0x800762B4u)
#define PACK_PAK_READ       AERO_ADDR(0x800754ACu, 0x80075474u)
#define PACK_PAK_WRITE      AERO_ADDR(0x80077464u, 0x800781DCu)
#define PACK_PAK_BLOCK      AERO_ADDR(0x8006E6C0u, 0x8007B660u)
#define DATA_CHECKSUM       AERO_ADDR(0x80077ED0u, 0x8007A4A0u)
#define PAK_STATUS          AERO_ADDR(0x800742F0u, 0x8006C234u)
#define PAK_READ            AERO_ADDR(0x80075290u, 0x80075260u)
#define PAK_WRITE           AERO_ADDR(0x80077260u, 0x80077FE0u)

#define LAST_COMMAND        AERO_GUEST(0x801AABD0u, 0x801A7BF0u)
#define PAK_BLOCK           AERO_GUEST(0x801AD350u, 0x801AA0F0u)
#define MOTOR_READY         AERO_GUEST(0x80093670u, 0x80093670u)
#define MOTOR_STOP_BLOCKS   AERO_GUEST(0x801AAC70u, 0x801AB3C0u)
#define MOTOR_START_BLOCKS  AERO_GUEST(0x801AAD70u, 0x801AB4C0u)
#define MOTOR_STOP_DATA     AERO_GUEST(0x801AAE70u, 0x801AB5C0u)
#define MOTOR_START_DATA    AERO_GUEST(0x801AAE90u, 0x801AB5E0u)

enum {
    FROM_SERIAL = 0,
    TO_SERIAL = 1,
    COMMAND_READ_PAK = 2,
    COMMAND_WRITE_PAK = 3,

    REPLY_SIZE = 0x28,
    REPLY_ERROR = 0x02,
    REPLY_DATA = 0x06,
    REPLY_CHECKSUM = 0x26,
    ERROR_BITS = 0xC0,
    PAK_DATA_SIZE = 32,

    PAK_FINE = 0,
    PAK_MISSING = 1,
    PAK_CHANGED = 2,
    PAK_CORRUPTED = 4,
    PAK_UNFORMATTED = 5,
    PAK_WRONG_DEVICE = 11,
};

static gpr start_dma(uint8_t* rdram, recomp_context* ctx, gpr direction, gpr block) {
    return sdk_call_2(rdram, ctx, START_SERIAL_DMA, direction, block);
}

static void wait_for_message(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr target) {
    sdk_call_3(rdram, ctx, SDK_OS_RECV_MESG, queue, target, OS_MESG_BLOCK);
}

static void request_channel_status(uint8_t* rdram, recomp_context* ctx, gpr channel) {
    if (aero_japan) sdk_call_1(rdram, ctx, PACK_PAK_REQUEST, 0);
    else sdk_call_1(rdram, ctx, PACK_CHANNEL_STATUS, channel);
}

static gpr parse_channel_status(uint8_t* rdram, recomp_context* ctx, gpr channel) {
    enum { STATUS_USA = 0x1C, STATUSES_JAPAN = 0x24, PRESENT_JAPAN = 0x37, STATUS_SIZE = 4 };
    if (!aero_japan) {
        const gpr status = ADD32(ctx->r29, STATUS_USA);
        sdk_call_2(rdram, ctx, PARSE_CHANNEL_STATUS, channel, status);
        return status;
    }
    const gpr statuses = ADD32(ctx->r29, STATUSES_JAPAN);
    sdk_call_2(rdram, ctx, PARSE_PAK_STATUS, ADD32(ctx->r29, PRESENT_JAPAN), statuses);
    return ADD32(statuses, S32((uint32_t)channel * STATUS_SIZE));
}

static gpr pak_status(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr channel) {
    enum { STATUS_FLAGS = 2, STATUS_ERROR = 3, FLAG_PRESENT = 1, FLAG_CHANGED = 2, FLAG_CHECKSUM = 4 };
    const gpr message = ADD32(ctx->r29, AERO_ADDR(0x20, 0x38));
    request_channel_status(rdram, ctx, channel);
    start_dma(rdram, ctx, TO_SERIAL, PAK_BLOCK);
    wait_for_message(rdram, ctx, queue, message);
    const gpr result = start_dma(rdram, ctx, FROM_SERIAL, PAK_BLOCK);
    wait_for_message(rdram, ctx, queue, message);
    const gpr status = parse_channel_status(rdram, ctx, channel);
    const uint8_t flags = MEM_BU(STATUS_FLAGS, status);
    if ((flags & FLAG_PRESENT) && (flags & FLAG_CHANGED)) return PAK_CHANGED;
    if (MEM_BU(STATUS_ERROR, status) != 0 || !(flags & FLAG_PRESENT)) return PAK_MISSING;
    return flags & FLAG_CHECKSUM ? PAK_CORRUPTED : result;
}

void sdk_aero_pak_status(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(0x0, ctx->r29) = (int32_t)ctx->r4;
    MEM_W(0x4, ctx->r29) = (int32_t)ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x28, 0x40));
    ctx->r2 = pak_status(rdram, ctx, ctx->r4, ctx->r5);
    ctx->r29 = caller_stack;
}

static uint8_t copy_reply(uint8_t* rdram, gpr reply, int32_t channel) {
    const gpr source = ADD32(PAK_BLOCK, channel > 0 ? channel : 0);
    for (int32_t i = 0; i < REPLY_SIZE; ++i) MEM_B(i, reply) = MEM_B(i, source);
    return (MEM_BU(REPLY_ERROR, reply) & ERROR_BITS) >> 4;
}

typedef struct {
    gpr queue, data, reply;
    int32_t channel;
    uint16_t address;
    uint8_t command;
} PakAccess;

static int checksum_matches(uint8_t* rdram, recomp_context* ctx, const PakAccess* access) {
    const int reading = access->command == COMMAND_READ_PAK;
    const gpr checked = reading ? ADD32(access->reply, REPLY_DATA) : access->data;
    gpr checksum = sdk_call_1(rdram, ctx, DATA_CHECKSUM, checked);
    if (reading && !aero_japan) checksum = (uint8_t)checksum;
    return checksum == MEM_BU(REPLY_CHECKSUM, access->reply);
}

typedef struct {
    int32_t error;
    int gone;
} PakResult;

static PakResult receive_pak_block(uint8_t* rdram, recomp_context* ctx, const PakAccess* access) {
    start_dma(rdram, ctx, FROM_SERIAL, PAK_BLOCK);
    wait_for_message(rdram, ctx, access->queue, 0);
    if (copy_reply(rdram, access->reply, access->channel) != 0) return (PakResult){PAK_MISSING, 0};
    if (!checksum_matches(rdram, ctx, access)) {
        const int32_t error = (int32_t)sdk_call_2(rdram, ctx, PAK_STATUS, access->queue, access->channel);
        return error != 0 ? (PakResult){error, 1} : (PakResult){PAK_CORRUPTED, 0};
    }
    for (int32_t i = 0; access->command == COMMAND_READ_PAK && i < PAK_DATA_SIZE; ++i) {
        MEM_B(i, access->data) = MEM_B(REPLY_DATA + i, access->reply);
    }
    return (PakResult){PAK_FINE, 0};
}

static void send_pak_request(uint8_t* rdram, recomp_context* ctx, const PakAccess* access) {
    if (access->command == COMMAND_READ_PAK) {
        sdk_call_2(rdram, ctx, PACK_PAK_READ, access->channel, access->address);
    } else {
        sdk_call_3(rdram, ctx, PACK_PAK_WRITE, access->channel, access->address, access->data);
    }
    start_dma(rdram, ctx, TO_SERIAL, PAK_BLOCK);
    wait_for_message(rdram, ctx, access->queue, 0);
}

static gpr access_pak(uint8_t* rdram, recomp_context* ctx, const PakAccess* access) {
    int32_t retries = 2;
    PakResult result;
    sdk_call(rdram, ctx, ACQUIRE_SERIAL);
    MEM_B(0, LAST_COMMAND) = (int8_t)access->command;
    send_pak_request(rdram, ctx, access);
    do {
        result = receive_pak_block(rdram, ctx, access);
    } while (!result.gone && result.error == PAK_CORRUPTED && retries-- >= 0);
    sdk_call(rdram, ctx, RELEASE_SERIAL);
    return result.error;
}

void sdk_aero_pak_read(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x60, 0x88));
    const PakAccess access = {ctx->r4, ctx->r7, ADD32(ctx->r29, AERO_ADDR(0x2C, 0x54)), (int32_t)ctx->r5,
                              (uint16_t)ctx->r6, COMMAND_READ_PAK};
    ctx->r2 = access_pak(rdram, ctx, &access);
    ctx->r29 = caller_stack;
}

void sdk_aero_pak_write(uint8_t* rdram, recomp_context* ctx) {
    enum { FORCED = 1, FIRST_FREE_BLOCK = 7 };
    const uint16_t address = (uint16_t)ctx->r6;
    if (MEM_W(0x10, ctx->r29) != FORCED && address < FIRST_FREE_BLOCK && address != 0) {
        ctx->r2 = 0;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x60, 0x80));
    const PakAccess access = {ctx->r4, ctx->r7, ADD32(ctx->r29, AERO_ADDR(0x2C, 0x4C)), (int32_t)ctx->r5, address,
                              COMMAND_WRITE_PAK};
    ctx->r2 = access_pak(rdram, ctx, &access);
    ctx->r29 = caller_stack;
}

enum {
    MOTOR_STATUS = 0x00,
    MOTOR_QUEUE = 0x04,
    MOTOR_CHANNEL = 0x08,
    MOTOR_BANK = 0x65,
    MOTOR_BANK_NUMBER = 0x80,
    BANK_BLOCK = 0x400,
    MOTOR_BLOCK = 0x600,
    MOTOR_BLOCK_SIZE = 0x40,
    MOTOR_START_CHECKSUM = 0xEB,
    MOTOR_STOP_CHECKSUM = 0,
};

static gpr write_bank(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr channel, gpr buffer) {
    MEM_W(0x10, ctx->r29) = 0;
    aero_guest_call(rdram, ctx, PAK_WRITE, queue, channel, BANK_BLOCK, buffer);
    return ctx->r2;
}

typedef struct {
    gpr queue, channel, buffer;
} MotorProbe;

static gpr select_bank(uint8_t* rdram, recomp_context* ctx, MotorProbe probe, uint8_t bank) {
    for (int32_t i = 0; i < PAK_DATA_SIZE; ++i) MEM_B(i, probe.buffer) = (int8_t)bank;
    gpr error = write_bank(rdram, ctx, probe.queue, probe.channel, probe.buffer);
    if (error == PAK_CHANGED) error = write_bank(rdram, ctx, probe.queue, probe.channel, probe.buffer);
    if (error != 0) return error;
    aero_guest_call(rdram, ctx, PAK_READ, probe.queue, probe.channel, BANK_BLOCK, probe.buffer);
    return ctx->r2 == PAK_CHANGED ? PAK_CORRUPTED : ctx->r2;
}

static uint8_t selected_bank(uint8_t* rdram, MotorProbe probe) { return MEM_BU(PAK_DATA_SIZE - 1, probe.buffer); }

static gpr find_motor(uint8_t* rdram, recomp_context* ctx, MotorProbe probe) {
    enum { MEMORY_BANK = 0xFE };
    if (!aero_japan) {
        const gpr error = select_bank(rdram, ctx, probe, MEMORY_BANK);
        if (error != 0) return error;
        if (selected_bank(rdram, probe) == MEMORY_BANK) return PAK_WRONG_DEVICE;
    }
    const gpr error = select_bank(rdram, ctx, probe, MOTOR_BANK_NUMBER);
    if (error != 0) return error;
    return selected_bank(rdram, probe) == MOTOR_BANK_NUMBER ? PAK_FINE : PAK_WRONG_DEVICE;
}

static void pack_motor_block(uint8_t* rdram, recomp_context* ctx, gpr channel, gpr data, gpr blocks) {
    const gpr block = ADD32(blocks, S32((uint32_t)channel * MOTOR_BLOCK_SIZE));
    if (!aero_japan) {
        aero_guest_call(rdram, ctx, PACK_PAK_BLOCK, channel, MOTOR_BLOCK, data, block);
        return;
    }
    const gpr saved[] = {ctx->r16, ctx->r17, ctx->r18, ctx->r19};
    ctx->r5 = block;
    ctx->r17 = data;
    ctx->r18 = channel;
    ctx->r19 = MOTOR_BLOCK;
    sdk_call(rdram, ctx, PACK_PAK_BLOCK);
    ctx->r16 = saved[0];
    ctx->r17 = saved[1];
    ctx->r18 = saved[2];
    ctx->r19 = saved[3];
}

static void prepare_motor_blocks(uint8_t* rdram, recomp_context* ctx, gpr channel) {
    for (int32_t i = 0; i < PAK_DATA_SIZE; ++i) {
        MEM_B(i, MOTOR_START_DATA) = 1;
        MEM_B(i, MOTOR_STOP_DATA) = 0;
    }
    pack_motor_block(rdram, ctx, channel, MOTOR_START_DATA, MOTOR_START_BLOCKS);
    pack_motor_block(rdram, ctx, channel, MOTOR_STOP_DATA, MOTOR_STOP_BLOCKS);
}

static gpr motor_ready(gpr channel) { return ADD32(MOTOR_READY, S32((uint32_t)channel << 2)); }

void sdk_osMotorInit(uint8_t* rdram, recomp_context* ctx) {
    const gpr motor = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x48, 0x68));
    const MotorProbe probe = {ctx->r4, ctx->r6, ADD32(ctx->r29, AERO_ADDR(0x20, 0x40))};
    MEM_W(MOTOR_QUEUE, motor) = (int32_t)probe.queue;
    MEM_W(MOTOR_CHANNEL, motor) = (int32_t)probe.channel;
    MEM_W(MOTOR_STATUS, motor) = 0;
    MEM_B(MOTOR_BANK, motor) = (int8_t)MOTOR_BANK_NUMBER;
    const gpr error = find_motor(rdram, ctx, probe);
    if (error == 0 && (aero_japan || MEM_W(0, motor_ready(probe.channel)) == 0)) {
        prepare_motor_blocks(rdram, ctx, probe.channel);
        if (!aero_japan) MEM_W(0, motor_ready(probe.channel)) = 1;
    }
    ctx->r2 = error;
    ctx->r29 = caller_stack;
}

typedef struct {
    gpr blocks, data;
    uint8_t checksum;
} MotorCommand;

static int motor_reply_matches(uint8_t* rdram, recomp_context* ctx, MotorCommand command, gpr reply) {
    const gpr expected = aero_japan ? command.checksum : sdk_call_1(rdram, ctx, DATA_CHECKSUM, command.data);
    return expected == MEM_BU(REPLY_CHECKSUM, reply);
}

static void run_motor(uint8_t* rdram, recomp_context* ctx, MotorCommand command) {
    enum { FRAME = 0x50, REPLY = 0x1C };
    const gpr motor = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr reply = ADD32(ctx->r29, REPLY);
    if (!aero_japan && MEM_W(0, motor_ready(MEM_W(MOTOR_CHANNEL, motor))) == 0) {
        ctx->r2 = PAK_UNFORMATTED;
        ctx->r29 = caller_stack;
        return;
    }
    sdk_call(rdram, ctx, ACQUIRE_SERIAL);
    MEM_B(0, LAST_COMMAND) = COMMAND_WRITE_PAK;
    const uint32_t channel = (uint32_t)MEM_W(MOTOR_CHANNEL, motor);
    start_dma(rdram, ctx, TO_SERIAL, ADD32(command.blocks, S32(channel * MOTOR_BLOCK_SIZE)));
    wait_for_message(rdram, ctx, MEM_W(MOTOR_QUEUE, motor), 0);
    start_dma(rdram, ctx, FROM_SERIAL, PAK_BLOCK);
    wait_for_message(rdram, ctx, MEM_W(MOTOR_QUEUE, motor), 0);
    gpr error = copy_reply(rdram, reply, MEM_W(MOTOR_CHANNEL, motor));
    if (error == 0 && !motor_reply_matches(rdram, ctx, command, reply)) error = PAK_CORRUPTED;
    sdk_call(rdram, ctx, RELEASE_SERIAL);
    ctx->r2 = error;
    ctx->r29 = caller_stack;
}

void sdk_osMotorStart(uint8_t* rdram, recomp_context* ctx) {
    run_motor(rdram, ctx, (MotorCommand){MOTOR_START_BLOCKS, MOTOR_START_DATA, MOTOR_START_CHECKSUM});
}

void sdk_osMotorStop(uint8_t* rdram, recomp_context* ctx) {
    run_motor(rdram, ctx, (MotorCommand){MOTOR_STOP_BLOCKS, MOTOR_STOP_DATA, MOTOR_STOP_CHECKSUM});
}

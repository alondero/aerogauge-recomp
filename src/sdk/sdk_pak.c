#include "sdk_kernel.h"
#include "../aero_pak_layout.h"

static gpr start_dma(uint8_t* rdram, recomp_context* ctx, gpr direction, gpr block) {
    return sdk_call_2(rdram, ctx, AERO_ENTRY(aero_start_serial_dma), direction, block);
}

static void wait_for_message(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr target) {
    sdk_call_3(rdram, ctx, AERO_ENTRY(osRecvMesg), queue, target, OS_MESG_BLOCK);
}

static void request_channel_status(uint8_t* rdram, recomp_context* ctx, gpr channel) {
    if (aero_japan) sdk_call_1(rdram, ctx, AERO_ENTRY(aero_pack_pak_request), 0);
    else sdk_call_1(rdram, ctx, AERO_ENTRY_US(aero_pack_channel_status), channel);
}

static gpr parse_channel_status(uint8_t* rdram, recomp_context* ctx, gpr channel) {
    enum { STATUS_USA = 0x1C, STATUSES_JAPAN = 0x24, PRESENT_JAPAN = 0x37 };
    if (!aero_japan) {
        const gpr status = ADD32(ctx->r29, STATUS_USA);
        sdk_call_2(rdram, ctx, AERO_ENTRY_US(aero_parse_channel_status), channel, status);
        return status;
    }
    const gpr statuses = ADD32(ctx->r29, STATUSES_JAPAN);
    sdk_call_2(rdram, ctx, AERO_ENTRY(aero_parse_pak_status), ADD32(ctx->r29, PRESENT_JAPAN), statuses);
    return ADD32(statuses, S32((uint32_t)channel * CHANNEL_STATUS_SIZE));
}

static gpr pak_status(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr channel) {
    const gpr message = ADD32(ctx->r29, AERO_BRANCH(0x20, 0x38));
    request_channel_status(rdram, ctx, channel);
    start_dma(rdram, ctx, DEVICE_WRITE, PAK_SERIAL_BLOCK);
    wait_for_message(rdram, ctx, queue, message);
    const gpr result = start_dma(rdram, ctx, DEVICE_READ, PAK_SERIAL_BLOCK);
    wait_for_message(rdram, ctx, queue, message);
    const gpr status = parse_channel_status(rdram, ctx, channel);
    const uint8_t flags = MEM_BU(CHANNEL_FLAGS, status);
    if ((flags & CHANNEL_PAK_PRESENT) && (flags & CHANNEL_PAK_CHANGED)) return PAK_CHANGED;
    if (MEM_BU(CHANNEL_ERROR, status) != 0 || !(flags & CHANNEL_PAK_PRESENT)) return PAK_MISSING;
    return flags & CHANNEL_CHECKSUM_FAILED ? PAK_NOT_RESPONDING : result;
}

void sdk_aero_pak_status(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(STACK_ARGUMENT(0), ctx->r29) = (int32_t)ctx->r4;
    MEM_W(STACK_ARGUMENT(1), ctx->r29) = (int32_t)ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x28, 0x40));
    ctx->r2 = pak_status(rdram, ctx, ctx->r4, ctx->r5);
    ctx->r29 = caller_stack;
}

static uint8_t copy_reply(uint8_t* rdram, gpr reply, int32_t channel) {
    enum { FIRST_CHANNEL = 0 };
    const gpr source = ADD32(PAK_SERIAL_BLOCK, channel > FIRST_CHANNEL ? channel : FIRST_CHANNEL);
    for (int32_t i = 0; i < PAK_PACKET_SIZE; ++i) MEM_B(i, reply) = MEM_B(i, source);
    return (MEM_BU(PACKET_ERROR, reply) & PACKET_ERROR_BITS) >> 4;
}

typedef struct {
    gpr queue, data, reply;
    int32_t channel;
    uint16_t address;
    uint8_t command;
} PakAccess;

static int checksum_matches(uint8_t* rdram, recomp_context* ctx, const PakAccess* access) {
    const int reading = access->command == PACKET_READ_PAK;
    const gpr checked = reading ? ADD32(access->reply, PAK_PACKET_DATA) : access->data;
    gpr checksum = sdk_call_1(rdram, ctx, AERO_ENTRY(aero_pak_data_checksum), checked);
    if (reading && !aero_japan) checksum = (uint8_t)checksum;
    return checksum == MEM_BU(PAK_PACKET_CHECKSUM, access->reply);
}

typedef struct {
    int32_t error;
    int gone;
} PakResult;

static PakResult receive_pak_block(uint8_t* rdram, recomp_context* ctx, const PakAccess* access) {
    start_dma(rdram, ctx, DEVICE_READ, PAK_SERIAL_BLOCK);
    wait_for_message(rdram, ctx, access->queue, 0);
    if (copy_reply(rdram, access->reply, access->channel) != 0) return (PakResult){PAK_MISSING, 0};
    if (!checksum_matches(rdram, ctx, access)) {
        const int32_t error =
            (int32_t)sdk_call_2(rdram, ctx, AERO_ENTRY(aero_pak_status), access->queue, access->channel);
        return error != 0 ? (PakResult){error, 1} : (PakResult){PAK_NOT_RESPONDING, 0};
    }
    for (int32_t i = 0; access->command == PACKET_READ_PAK && i < PAK_BLOCK_SIZE; ++i) {
        MEM_B(i, access->data) = MEM_B(PAK_PACKET_DATA + i, access->reply);
    }
    return (PakResult){PAK_OK, 0};
}

static void send_pak_request(uint8_t* rdram, recomp_context* ctx, const PakAccess* access) {
    if (access->command == PACKET_READ_PAK) {
        sdk_call_2(rdram, ctx, AERO_ENTRY(aero_pack_pak_read), access->channel, access->address);
    } else {
        sdk_call_3(rdram, ctx, AERO_ENTRY(aero_pack_pak_write), access->channel, access->address, access->data);
    }
    start_dma(rdram, ctx, DEVICE_WRITE, PAK_SERIAL_BLOCK);
    wait_for_message(rdram, ctx, access->queue, 0);
}

static gpr access_pak(uint8_t* rdram, recomp_context* ctx, const PakAccess* access) {
    int32_t retries = 2;
    PakResult result;
    sdk_call(rdram, ctx, AERO_ENTRY(aero_acquire_serial));
    GLOBAL_B(SERIAL_LAST_COMMAND) = (int8_t)access->command;
    send_pak_request(rdram, ctx, access);
    do {
        result = receive_pak_block(rdram, ctx, access);
    } while (!result.gone && result.error == PAK_NOT_RESPONDING && retries-- >= 0);
    sdk_call(rdram, ctx, AERO_ENTRY(aero_release_serial));
    return result.error;
}

void sdk_aero_pak_read(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x60, 0x88));
    const PakAccess access = {ctx->r4, ctx->r7, ADD32(ctx->r29, AERO_BRANCH(0x2C, 0x54)), (int32_t)ctx->r5,
                              (uint16_t)ctx->r6, PACKET_READ_PAK};
    ctx->r2 = access_pak(rdram, ctx, &access);
    ctx->r29 = caller_stack;
}

void sdk_aero_pak_write(uint8_t* rdram, recomp_context* ctx) {
    enum { ID_AREA_ALLOWED = 1, LABEL_BLOCK = 7 };
    const uint16_t address = (uint16_t)ctx->r6;
    if (MEM_W(STACK_ARGUMENT(4), ctx->r29) != ID_AREA_ALLOWED && address < LABEL_BLOCK && address != 0) {
        ctx->r2 = 0;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x60, 0x80));
    const PakAccess access = {ctx->r4, ctx->r7, ADD32(ctx->r29, AERO_BRANCH(0x2C, 0x4C)), (int32_t)ctx->r5, address,
                              PACKET_WRITE_PAK};
    ctx->r2 = access_pak(rdram, ctx, &access);
    ctx->r29 = caller_stack;
}

enum {
    MOTOR_BANK_NUMBER = 0x80,
    MOTOR_START_CHECKSUM = 0xEB,
    MOTOR_STOP_CHECKSUM = 0,
};

static gpr write_bank(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr channel, gpr buffer) {
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = 0;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_pak_write), queue, channel, BANK_SELECT_BLOCK, buffer);
    return ctx->r2;
}

typedef struct {
    gpr queue, channel, buffer;
} MotorProbe;

static gpr select_bank(uint8_t* rdram, recomp_context* ctx, MotorProbe probe, uint8_t bank) {
    for (int32_t i = 0; i < PAK_BLOCK_SIZE; ++i) MEM_B(i, probe.buffer) = (int8_t)bank;
    gpr error = write_bank(rdram, ctx, probe.queue, probe.channel, probe.buffer);
    if (error == PAK_CHANGED) error = write_bank(rdram, ctx, probe.queue, probe.channel, probe.buffer);
    if (error != 0) return error;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_pak_read), probe.queue, probe.channel, BANK_SELECT_BLOCK, probe.buffer);
    return ctx->r2 == PAK_CHANGED ? PAK_NOT_RESPONDING : ctx->r2;
}

static uint8_t selected_bank(uint8_t* rdram, MotorProbe probe) {
    enum { LAST_BYTE = PAK_BLOCK_SIZE - 1 };
    return MEM_BU(LAST_BYTE, probe.buffer);
}

static gpr find_motor(uint8_t* rdram, recomp_context* ctx, MotorProbe probe) {
    enum { MEMORY_BANK = 0xFE };
    if (!aero_japan) {
        const gpr error = select_bank(rdram, ctx, probe, MEMORY_BANK);
        if (error != 0) return error;
        if (selected_bank(rdram, probe) == MEMORY_BANK) return PAK_WRONG_DEVICE;
    }
    const gpr error = select_bank(rdram, ctx, probe, MOTOR_BANK_NUMBER);
    if (error != 0) return error;
    return selected_bank(rdram, probe) == MOTOR_BANK_NUMBER ? PAK_OK : PAK_WRONG_DEVICE;
}

static void pack_motor_block(uint8_t* rdram, recomp_context* ctx, gpr channel, gpr data, gpr blocks) {
    const gpr block = ADD32(blocks, S32((uint32_t)channel * SERIAL_BLOCK_SIZE));
    if (!aero_japan) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_pack_pak_write_block), channel, MOTOR_BLOCK, data, block);
        return;
    }
    const gpr saved[] = {ctx->r16, ctx->r17, ctx->r18, ctx->r19};
    ctx->r5 = block;
    ctx->r17 = data;
    ctx->r18 = channel;
    ctx->r19 = MOTOR_BLOCK;
    sdk_call(rdram, ctx, AERO_ENTRY(aero_pack_pak_write_block));
    ctx->r16 = saved[0];
    ctx->r17 = saved[1];
    ctx->r18 = saved[2];
    ctx->r19 = saved[3];
}

static void prepare_motor_blocks(uint8_t* rdram, recomp_context* ctx, gpr channel) {
    for (int32_t i = 0; i < PAK_BLOCK_SIZE; ++i) {
        MEM_B(i, MOTOR_START_DATA) = 1;
        MEM_B(i, MOTOR_STOP_DATA) = 0;
    }
    pack_motor_block(rdram, ctx, channel, MOTOR_START_DATA, MOTOR_START_BLOCKS);
    pack_motor_block(rdram, ctx, channel, MOTOR_STOP_DATA, MOTOR_STOP_BLOCKS);
}

static gpr motor_ready(gpr channel) {
    enum { FLAG_SIZE = 4 };
    return ADD32(MOTOR_READY, S32((uint32_t)channel * FLAG_SIZE));
}

void sdk_osMotorInit(uint8_t* rdram, recomp_context* ctx) {
    const gpr motor = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x48, 0x68));
    const MotorProbe probe = {ctx->r4, ctx->r6, ADD32(ctx->r29, AERO_BRANCH(0x20, 0x40))};
    MEM_W(PAK_QUEUE, motor) = (int32_t)probe.queue;
    MEM_W(PAK_CHANNEL, motor) = (int32_t)probe.channel;
    MEM_W(PAK_FLAGS, motor) = 0;
    MEM_B(PAK_ACTIVE_BANK, motor) = (int8_t)MOTOR_BANK_NUMBER;
    const gpr error = find_motor(rdram, ctx, probe);
    if (error == 0 && (aero_japan || POINTEE_W(motor_ready(probe.channel)) == 0)) {
        prepare_motor_blocks(rdram, ctx, probe.channel);
        if (!aero_japan) POINTEE_W(motor_ready(probe.channel)) = 1;
    }
    ctx->r2 = error;
    ctx->r29 = caller_stack;
}

typedef struct {
    gpr blocks, data;
    uint8_t checksum;
} MotorCommand;

static int motor_reply_matches(uint8_t* rdram, recomp_context* ctx, MotorCommand command, gpr reply) {
    const gpr expected =
        aero_japan ? command.checksum : sdk_call_1(rdram, ctx, AERO_ENTRY(aero_pak_data_checksum), command.data);
    return expected == MEM_BU(PAK_PACKET_CHECKSUM, reply);
}

static void run_motor(uint8_t* rdram, recomp_context* ctx, MotorCommand command) {
    enum { FRAME = 0x50, REPLY = 0x1C };
    const gpr motor = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr reply = ADD32(ctx->r29, REPLY);
    if (!aero_japan && POINTEE_W(motor_ready(MEM_W(PAK_CHANNEL, motor))) == 0) {
        ctx->r2 = PAK_INVALID;
        ctx->r29 = caller_stack;
        return;
    }
    sdk_call(rdram, ctx, AERO_ENTRY(aero_acquire_serial));
    GLOBAL_B(SERIAL_LAST_COMMAND) = PACKET_WRITE_PAK;
    const uint32_t channel = (uint32_t)MEM_W(PAK_CHANNEL, motor);
    start_dma(rdram, ctx, DEVICE_WRITE, ADD32(command.blocks, S32(channel * SERIAL_BLOCK_SIZE)));
    wait_for_message(rdram, ctx, MEM_W(PAK_QUEUE, motor), 0);
    start_dma(rdram, ctx, DEVICE_READ, PAK_SERIAL_BLOCK);
    wait_for_message(rdram, ctx, MEM_W(PAK_QUEUE, motor), 0);
    gpr error = copy_reply(rdram, reply, MEM_W(PAK_CHANNEL, motor));
    if (error == 0 && !motor_reply_matches(rdram, ctx, command, reply)) error = PAK_NOT_RESPONDING;
    sdk_call(rdram, ctx, AERO_ENTRY(aero_release_serial));
    ctx->r2 = error;
    ctx->r29 = caller_stack;
}

void sdk_osMotorStart(uint8_t* rdram, recomp_context* ctx) {
    run_motor(rdram, ctx, (MotorCommand){MOTOR_START_BLOCKS, MOTOR_START_DATA, MOTOR_START_CHECKSUM});
}

void sdk_osMotorStop(uint8_t* rdram, recomp_context* ctx) {
    run_motor(rdram, ctx, (MotorCommand){MOTOR_STOP_BLOCKS, MOTOR_STOP_DATA, MOTOR_STOP_CHECKSUM});
}

#include "sdk/sdk_kernel.h"

enum {
    PACKET_TYPE_LOW = 4,
    PACKET_TYPE_HIGH = 5,
    PACKET_FLAGS = 6,
    PAK_ADDRESS_SHIFT = 5,
    FIRST_CHANNEL = 0,
};

typedef struct {
    uint8_t bytes[PACKET_SIZE];
} Packet;

static void fill_block(uint8_t* rdram, gpr block, int32_t words, int32_t value) {
    for (int32_t i = 0; i < words; ++i) ELEMENT_W(block, i) = value;
    MEM_W(SERIAL_BLOCK_STATUS, block) = 1;
}

static void begin_pak_block(uint8_t* rdram) {
    if (aero_japan) fill_block(rdram, PAK_SERIAL_BLOCK, SERIAL_PACKET_WORDS, 0);
    MEM_W(SERIAL_BLOCK_STATUS, PAK_SERIAL_BLOCK) = 1;
}

static gpr put_bytes(uint8_t* rdram, gpr target, const uint8_t* bytes, int32_t count) {
    for (int32_t i = 0; i < count; ++i) MEM_B(i, target) = (int8_t)bytes[i];
    return ADD32(target, count);
}

static void put_for_each_controller(uint8_t* rdram, gpr block, Packet packet) {
    gpr target = block;
    for (int32_t i = 0; i < GLOBAL_BU(SERIAL_CONTROLLER_COUNT); ++i) {
        target = put_bytes(rdram, target, packet.bytes, PACKET_SIZE);
    }
    POINTEE_B(target) = (int8_t)PACKET_END;
}

static Packet request_packet(uint8_t command) {
    return (Packet){{PACKET_PADDING, 1, 3, command, PACKET_PADDING, PACKET_PADDING, PACKET_PADDING, PACKET_PADDING}};
}

void aero_pack_controller_request(uint8_t* rdram, recomp_context* ctx) {
    fill_block(rdram, CONTROLLER_SERIAL_BLOCK, SERIAL_PACKET_WORDS, 0);
    put_for_each_controller(rdram, CONTROLLER_SERIAL_BLOCK, request_packet((uint8_t)ctx->r4));
}

void aero_pack_button_read(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    fill_block(rdram, CONTROLLER_SERIAL_BLOCK, SERIAL_PACKET_WORDS, 0);
    put_for_each_controller(rdram, CONTROLLER_SERIAL_BLOCK,
                            (Packet){{PACKET_PADDING, 1, 4, PACKET_READ_BUTTONS, 0xFF, 0xFF, 0xFF, 0xFF}});
}

void aero_pack_pak_request(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t command = (uint8_t)ctx->r4;
    GLOBAL_B(SERIAL_LAST_COMMAND) = (int8_t)command;
    begin_pak_block(rdram);
    put_for_each_controller(rdram, PAK_SERIAL_BLOCK, request_packet(command));
}

typedef struct {
    uint8_t error;
    int16_t type;
    uint8_t flags;
} Reply;

static Reply read_reply(uint8_t* rdram, gpr reply) {
    return (Reply){(MEM_BU(PACKET_ERROR, reply) & PACKET_ERROR_BITS) >> 4,
                   (int16_t)(MEM_BU(PACKET_TYPE_HIGH, reply) << 8 | MEM_BU(PACKET_TYPE_LOW, reply)),
                   MEM_BU(PACKET_FLAGS, reply)};
}

static void store_identity(uint8_t* rdram, gpr status, Reply reply) {
    MEM_H(CHANNEL_TYPE, status) = reply.type;
    MEM_B(CHANNEL_FLAGS, status) = (int8_t)reply.flags;
}

static uint8_t parse_reply(uint8_t* rdram, gpr packet, gpr status) {
    const Reply reply = read_reply(rdram, packet);
    MEM_B(CHANNEL_ERROR, status) = (int8_t)reply.error;
    if (reply.error == 0) store_identity(rdram, status, reply);
    return reply.error;
}

static void parse_controllers(uint8_t* rdram, gpr block, gpr present, gpr statuses) {
    uint8_t connected = 0;
    for (int32_t i = 0; i < GLOBAL_BU(SERIAL_CONTROLLER_COUNT); ++i) {
        const uint8_t error =
            parse_reply(rdram, ADD32(block, i * PACKET_SIZE), ADD32(statuses, i * CHANNEL_STATUS_SIZE));
        if (error == 0) connected |= (uint8_t)(1u << (i & 31));
    }
    POINTEE_B(present) = (int8_t)connected;
}

void aero_parse_controllers(uint8_t* rdram, recomp_context* ctx) {
    parse_controllers(rdram, CONTROLLER_SERIAL_BLOCK, ctx->r4, ctx->r5);
}

void aero_parse_pak_status(uint8_t* rdram, recomp_context* ctx) {
    parse_controllers(rdram, PAK_SERIAL_BLOCK, ctx->r4, ctx->r5);
}

static void pack_eeprom(uint8_t* rdram, const uint8_t* packet, int32_t size) {
    fill_block(rdram, EEPROM_SERIAL_BLOCK, SERIAL_PACKET_WORDS, 0xFF);
    GLOBAL_W(EEPROM_SERIAL_BLOCK) = 0;
    const gpr end = put_bytes(rdram, ADD32(EEPROM_SERIAL_BLOCK, EEPROM_SKIPPED_CHANNELS), packet, size);
    POINTEE_B(end) = (int8_t)PACKET_END;
}

void aero_pack_eeprom_read(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t packet[12] = {2, 8, PACKET_READ_EEPROM, (uint8_t)ctx->r4};
    pack_eeprom(rdram, packet, sizeof(packet));
}

void aero_pack_eeprom_write(uint8_t* rdram, recomp_context* ctx) {
    enum { HEADER = 4, DATA = 8 };
    uint8_t packet[HEADER + DATA] = {10, 1, PACKET_WRITE_EEPROM, (uint8_t)ctx->r4};
    for (int32_t i = 0; i < DATA; ++i) packet[HEADER + i] = MEM_BU(i, ctx->r5);
    pack_eeprom(rdram, packet, sizeof(packet));
}

static int32_t transfer_block(uint8_t* rdram, recomp_context* ctx, int32_t direction, gpr block, gpr queue,
                              gpr message) {
    const int32_t error =
        (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_start_serial_dma), direction, block, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osRecvMesg), queue, message, OS_MESG_BLOCK, 0);
    return error;
}

void aero_query_eeprom(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = ctx->r4;
    const gpr status = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    const gpr packet = ADD32(EEPROM_SERIAL_BLOCK, EEPROM_SKIPPED_CHANNELS);
    fill_block(rdram, EEPROM_SERIAL_BLOCK, SERIAL_PACKET_WORDS, 0);
    const gpr end = put_bytes(rdram, packet, request_packet(PACKET_STATUS).bytes, PACKET_SIZE);
    POINTEE_B(end) = (int8_t)PACKET_END;
    transfer_block(rdram, ctx, DEVICE_WRITE, EEPROM_SERIAL_BLOCK, queue, 0);
    GLOBAL_B(SERIAL_LAST_COMMAND) = aero_japan ? PACKET_WRITE_EEPROM : PACKET_STATUS;
    int32_t error = transfer_block(rdram, ctx, DEVICE_READ, EEPROM_SERIAL_BLOCK, queue, 0);
    if (error == 0) {
        GLOBAL_W(EEPROM_SERIAL_BLOCK) = 0;
        const Reply reply = read_reply(rdram, packet);
        MEM_B(CHANNEL_ERROR, status) = (int8_t)reply.error;
        store_identity(rdram, status, reply);
        error = MEM_BU(CHANNEL_ERROR, status);
    }
    ctx->r2 = error;
    ctx->r29 = caller_stack;
}

void aero_find_paks(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40, MESSAGE = 0x38, PRESENT = 0x37, STATUSES = 0x24, ATTEMPTS = 3 };
    const gpr queue = ctx->r4;
    const gpr found = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr message = ADD32(ctx->r29, MESSAGE);
    const gpr statuses = ADD32(ctx->r29, STATUSES);
    int32_t error = 0;
    int32_t attempts = ATTEMPTS;
    LOOKUP_FUNC(AERO_ENTRY(aero_acquire_serial))(rdram, ctx);
    do {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_pack_pak_request), PACKET_STATUS, 0, 0, 0);
        transfer_block(rdram, ctx, DEVICE_WRITE, PAK_SERIAL_BLOCK, queue, message);
        error = transfer_block(rdram, ctx, DEVICE_READ, PAK_SERIAL_BLOCK, queue, message);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_parse_pak_status), ADD32(ctx->r29, PRESENT), statuses, 0, 0);
        const int32_t count = GLOBAL_BU(SERIAL_CONTROLLER_COUNT);
        int32_t checked = 0;
        while (checked < count &&
               (MEM_BU(checked * CHANNEL_STATUS_SIZE + CHANNEL_FLAGS, statuses) & CHANNEL_CHECKSUM_FAILED) != 0) {
            ++checked;
        }
        attempts = checked == count ? 0 : attempts - 1;
    } while (attempts > 0);
    uint8_t inserted = 0;
    for (int32_t i = 0; i < GLOBAL_BU(SERIAL_CONTROLLER_COUNT); ++i) {
        const gpr status = ADD32(statuses, i * CHANNEL_STATUS_SIZE);
        if (MEM_BU(CHANNEL_ERROR, status) == 0 && (MEM_BU(CHANNEL_FLAGS, status) & CHANNEL_PAK_PRESENT) != 0) {
            inserted |= (uint8_t)(1u << (i & 31));
        }
    }
    LOOKUP_FUNC(AERO_ENTRY(aero_release_serial))(rdram, ctx);
    POINTEE_B(found) = (int8_t)inserted;
    ctx->r2 = error;
    ctx->r29 = caller_stack;
}

enum { PAK_FRAME = 0x48, PAK_PACKET = 0x1C };

static gpr skip_channels(uint8_t* rdram, gpr block, int32_t channels) {
    for (int32_t i = 0; i < channels; ++i) MEM_B(i, block) = 0;
    return channels > 0 ? ADD32(block, channels) : block;
}

static gpr begin_pak_packet(uint8_t* rdram, recomp_context* ctx, uint8_t command, uint16_t address) {
    enum { COMMAND_AND_ADDRESS = 3, CHECKSUM = 1 };
    const int reading = command == PACKET_READ_PAK;
    const uint8_t header[] = {PACKET_PADDING, reading ? COMMAND_AND_ADDRESS : COMMAND_AND_ADDRESS + PAK_BLOCK_SIZE,
                              reading ? PAK_BLOCK_SIZE + CHECKSUM : CHECKSUM, command};
    const gpr packet = ADD32(ctx->r29, PAK_PACKET);
    put_bytes(rdram, packet, header, sizeof(header));
    const gpr checksum = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_pak_address_checksum), address, 0, 0, 0);
    MEM_B(PAK_PACKET_CHECKSUM, packet) = (int8_t)PACKET_PADDING;
    MEM_H(PAK_PACKET_ADDRESS, packet) = (int16_t)(checksum | (uint32_t)address << PAK_ADDRESS_SHIFT);
    return packet;
}

static void put_pak_packet(uint8_t* rdram, gpr block, int32_t channel, gpr packet) {
    const gpr target = skip_channels(rdram, block, channel);
    for (int32_t i = 0; i < PAK_PACKET_SIZE; ++i) MEM_B(i, target) = MEM_B(i, packet);
    MEM_B(PAK_PACKET_SIZE, target) = (int8_t)PACKET_END;
}

typedef struct {
    gpr block, data;
    int32_t channel;
    uint16_t address;
} PakWrite;

static PakWrite pak_write_arguments(recomp_context* ctx, gpr block) {
    return (PakWrite){block, ctx->r6, (int32_t)ctx->r4, (uint16_t)ctx->r5};
}

static void pack_pak_write(uint8_t* rdram, recomp_context* ctx, PakWrite write) {
    const gpr caller_stack = aero_guest_enter(ctx, PAK_FRAME);
    const gpr packet = begin_pak_packet(rdram, ctx, PACKET_WRITE_PAK, write.address);
    for (int32_t i = 0; i < PAK_BLOCK_SIZE; ++i) MEM_B(PAK_PACKET_DATA + i, packet) = MEM_B(i, write.data);
    put_pak_packet(rdram, write.block, write.channel, packet);
    ctx->r29 = caller_stack;
}

void aero_pack_pak_read(uint8_t* rdram, recomp_context* ctx) {
    const int32_t channel = (int32_t)ctx->r4;
    const uint16_t address = (uint16_t)ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, PAK_FRAME);
    begin_pak_block(rdram);
    const gpr packet = begin_pak_packet(rdram, ctx, PACKET_READ_PAK, address);
    for (int32_t i = 0; i < PAK_BLOCK_SIZE; ++i) MEM_B(PAK_PACKET_DATA + i, packet) = (int8_t)PACKET_PADDING;
    put_pak_packet(rdram, PAK_SERIAL_BLOCK, channel, packet);
    ctx->r29 = caller_stack;
}

void aero_pack_channel_status(uint8_t* rdram, recomp_context* ctx) {
    static const uint8_t k_packet[] = {1, 3, PACKET_STATUS, 0xFF, 0xFF, 0xFF};
    GLOBAL_B(SERIAL_LAST_COMMAND) = PACKET_STATUS;
    MEM_W(SERIAL_BLOCK_STATUS, PAK_SERIAL_BLOCK) = 1;
    const gpr target = skip_channels(rdram, PAK_SERIAL_BLOCK, (int32_t)ctx->r4);
    POINTEE_B(put_bytes(rdram, target, k_packet, sizeof(k_packet))) = (int8_t)PACKET_END;
}

void aero_parse_channel_status(uint8_t* rdram, recomp_context* ctx) {
    enum { OMITTED_PADDING = 1 };
    const int32_t channel = (int32_t)ctx->r4;
    parse_reply(rdram, ADD32(PAK_SERIAL_BLOCK, (channel > FIRST_CHANNEL ? channel : FIRST_CHANNEL) - OMITTED_PADDING),
                ctx->r5);
}

void aero_pack_pak_write(uint8_t* rdram, recomp_context* ctx) {
    begin_pak_block(rdram);
    pack_pak_write(rdram, ctx, pak_write_arguments(ctx, PAK_SERIAL_BLOCK));
}

static PakWrite take_register_arguments(uint8_t* rdram, recomp_context* ctx) {
    const PakWrite write = {ctx->r5, ctx->r17, (int32_t)ctx->r18, (uint16_t)ctx->r19};
    MEM_W(STACK_ARGUMENT(1), ctx->r29) = (int32_t)ctx->r19;
    ctx->r16 = ADD32(write.block, (write.channel > FIRST_CHANNEL ? write.channel : FIRST_CHANNEL) + PAK_PACKET_SIZE);
    ctx->r17 = ADD32(write.data, PAK_BLOCK_SIZE);
    ctx->r19 = write.address;
    return write;
}

void aero_pack_pak_write_block(uint8_t* rdram, recomp_context* ctx) {
    const PakWrite write = aero_japan ? take_register_arguments(rdram, ctx) : pak_write_arguments(ctx, ctx->r7);
    fill_block(rdram, write.block, SERIAL_PACKET_WORDS, 0);
    pack_pak_write(rdram, ctx, write);
}

void aero_pak_address_checksum(uint8_t* rdram, recomp_context* ctx) {
    enum { BITS = 16, TOP_BIT = 0x400, POLYNOMIAL = 0x15, CARRY = 0x10 };
    (void)rdram;
    uint32_t address = (uint16_t)ctx->r4;
    uint8_t checksum = 0;
    for (int bit = 0; bit < BITS; ++bit) {
        const uint8_t feedback = (checksum & CARRY) != 0 ? POLYNOMIAL : 0;
        checksum = (uint8_t)(checksum << 1 | ((address & TOP_BIT) != 0)) ^ feedback;
        address <<= 1;
    }
    ctx->r2 = checksum & 0x1F;
}

void aero_pak_data_checksum(uint8_t* rdram, recomp_context* ctx) {
    enum { POLYNOMIAL = 0x85, CARRY = 0x80 };
    uint8_t checksum = 0;
    for (int32_t i = 0; i <= PAK_BLOCK_SIZE; ++i) {
        for (int bit = 7; bit >= 0; --bit) {
            const uint8_t feedback = (checksum & CARRY) != 0 ? POLYNOMIAL : 0;
            const int input = i < PAK_BLOCK_SIZE && (MEM_BU(i, ctx->r4) >> bit & 1) != 0;
            checksum = (uint8_t)(checksum << 1 | input) ^ feedback;
        }
    }
    ctx->r2 = checksum;
}

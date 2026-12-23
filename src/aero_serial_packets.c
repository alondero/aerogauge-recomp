#include "aero_guest_sdk.h"

#define CONTROLLER_BLOCK AERO_GUEST(0x801AAB90u, 0x801A7BB0u)
#define EEPROM_BLOCK     AERO_GUEST(0x801AAC30u, 0x801A7C60u)
#define PAK_BLOCK        AERO_GUEST(0x801AD350u, 0x801AA0F0u)
#define LAST_COMMAND     AERO_GUEST(0x801AABD0u, 0x801A7BF0u)
#define CONTROLLER_COUNT AERO_GUEST(0x801AABD1u, 0x801A7BF1u)
#define SERIAL_DMA       AERO_ADDR(0x80074240u, 0x80074560u)
#define ADDRESS_CHECKSUM AERO_ADDR(0x80077E20u, 0x8007A3F0u)
#define PACK_REQUEST     AERO_ADDR(0x80077C80u, 0x800761D4u)
#define PARSE_STATUS     AERO_ADDR(0x80077D50u, 0x800762B4u)
#define ACQUIRE_SERIAL   AERO_ADDR(0x800740F0u, 0x80074410u)
#define RELEASE_SERIAL   AERO_ADDR(0x80074134u, 0x80074454u)

enum {
    BLOCK_WORDS = 15,
    BLOCK_STATUS = 0x3C,
    PACKET_SIZE = 8,
    END_OF_PACKETS = 0xFE,
    PADDING = 0xFF,

    COMMAND_STATUS = 0,
    COMMAND_READ_BUTTONS = 1,
    COMMAND_READ_PAK = 2,
    COMMAND_WRITE_PAK = 3,
    COMMAND_READ_EEPROM = 4,
    COMMAND_WRITE_EEPROM = 5,

    REPLY_ERROR = 2,
    REPLY_TYPE_LOW = 4,
    REPLY_TYPE_HIGH = 5,
    REPLY_STATUS = 6,
    ERROR_BITS = 0xC0,

    STATUS_TYPE = 0,
    STATUS_FLAGS = 2,
    STATUS_ERROR = 3,
    STATUS_SIZE = 4,

    PAK_ADDRESS_SHIFT = 5,
    PAK_PACKET_SIZE = 0x28,
    PAK_DATA_SIZE = 0x20,
};

typedef struct {
    uint8_t bytes[PACKET_SIZE];
} Packet;

static void fill_block(uint8_t* rdram, gpr block, int32_t words, int32_t value) {
    for (int32_t i = 0; i < words; ++i) MEM_W(i * 4, block) = value;
    MEM_W(BLOCK_STATUS, block) = 1;
}

static void begin_pak_block(uint8_t* rdram) {
    if (aero_japan) fill_block(rdram, PAK_BLOCK, BLOCK_WORDS, 0);
    MEM_W(BLOCK_STATUS, PAK_BLOCK) = 1;
}

static gpr put_bytes(uint8_t* rdram, gpr target, const uint8_t* bytes, int32_t count) {
    for (int32_t i = 0; i < count; ++i) MEM_B(i, target) = (int8_t)bytes[i];
    return ADD32(target, count);
}

static void put_for_each_controller(uint8_t* rdram, gpr block, Packet packet) {
    gpr target = block;
    for (int32_t i = 0; i < MEM_BU(0, CONTROLLER_COUNT); ++i) {
        target = put_bytes(rdram, target, packet.bytes, PACKET_SIZE);
    }
    MEM_B(0, target) = (int8_t)END_OF_PACKETS;
}

static Packet request_packet(uint8_t command) {
    return (Packet){{PADDING, 1, 3, command, PADDING, PADDING, PADDING, PADDING}};
}

void aero_pack_controller_request(uint8_t* rdram, recomp_context* ctx) {
    fill_block(rdram, CONTROLLER_BLOCK, BLOCK_WORDS, 0);
    put_for_each_controller(rdram, CONTROLLER_BLOCK, request_packet((uint8_t)ctx->r4));
}

void aero_pack_button_read(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    fill_block(rdram, CONTROLLER_BLOCK, BLOCK_WORDS, 0);
    put_for_each_controller(rdram, CONTROLLER_BLOCK,
                            (Packet){{PADDING, 1, 4, COMMAND_READ_BUTTONS, 0xFF, 0xFF, 0xFF, 0xFF}});
}

void aero_pack_pak_request(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t command = (uint8_t)ctx->r4;
    MEM_B(0, LAST_COMMAND) = (int8_t)command;
    begin_pak_block(rdram);
    put_for_each_controller(rdram, PAK_BLOCK, request_packet(command));
}

typedef struct {
    uint8_t error;
    int16_t type;
    uint8_t flags;
} Reply;

static Reply read_reply(uint8_t* rdram, gpr reply) {
    return (Reply){(MEM_BU(REPLY_ERROR, reply) & ERROR_BITS) >> 4,
                   (int16_t)(MEM_BU(REPLY_TYPE_HIGH, reply) << 8 | MEM_BU(REPLY_TYPE_LOW, reply)),
                   MEM_BU(REPLY_STATUS, reply)};
}

static void store_identity(uint8_t* rdram, gpr status, Reply reply) {
    MEM_H(STATUS_TYPE, status) = reply.type;
    MEM_B(STATUS_FLAGS, status) = (int8_t)reply.flags;
}

static uint8_t parse_reply(uint8_t* rdram, gpr packet, gpr status) {
    const Reply reply = read_reply(rdram, packet);
    MEM_B(STATUS_ERROR, status) = (int8_t)reply.error;
    if (reply.error == 0) store_identity(rdram, status, reply);
    return reply.error;
}

static void parse_controllers(uint8_t* rdram, gpr block, gpr present, gpr statuses) {
    uint8_t connected = 0;
    for (int32_t i = 0; i < MEM_BU(0, CONTROLLER_COUNT); ++i) {
        const uint8_t error = parse_reply(rdram, ADD32(block, i * PACKET_SIZE), ADD32(statuses, i * STATUS_SIZE));
        if (error == 0) connected |= (uint8_t)(1u << (i & 31));
    }
    MEM_B(0, present) = (int8_t)connected;
}

void aero_parse_controllers(uint8_t* rdram, recomp_context* ctx) {
    parse_controllers(rdram, CONTROLLER_BLOCK, ctx->r4, ctx->r5);
}

void aero_parse_pak_status(uint8_t* rdram, recomp_context* ctx) {
    parse_controllers(rdram, PAK_BLOCK, ctx->r4, ctx->r5);
}

static void pack_eeprom(uint8_t* rdram, const uint8_t* packet, int32_t size) {
    enum { SKIPPED_CHANNELS = 4 };
    fill_block(rdram, EEPROM_BLOCK, BLOCK_WORDS, 0xFF);
    MEM_W(0, EEPROM_BLOCK) = 0;
    const gpr end = put_bytes(rdram, ADD32(EEPROM_BLOCK, SKIPPED_CHANNELS), packet, size);
    MEM_B(0, end) = (int8_t)END_OF_PACKETS;
}

void aero_pack_eeprom_read(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t packet[12] = {2, 8, COMMAND_READ_EEPROM, (uint8_t)ctx->r4};
    pack_eeprom(rdram, packet, sizeof(packet));
}

void aero_pack_eeprom_write(uint8_t* rdram, recomp_context* ctx) {
    enum { HEADER = 4, DATA = 8 };
    uint8_t packet[HEADER + DATA] = {10, 1, COMMAND_WRITE_EEPROM, (uint8_t)ctx->r4};
    for (int32_t i = 0; i < DATA; ++i) packet[HEADER + i] = MEM_BU(i, ctx->r5);
    pack_eeprom(rdram, packet, sizeof(packet));
}

static int32_t transfer_block(uint8_t* rdram, recomp_context* ctx, int32_t direction, gpr block, gpr queue,
                              gpr message) {
    const int32_t error = (int32_t)aero_guest_result(rdram, ctx, SERIAL_DMA, direction, block, 0, 0);
    aero_guest_call(rdram, ctx, SDK_OS_RECV_MESG, queue, message, OS_MESG_BLOCK, 0);
    return error;
}

enum { FROM_DEVICE = 0, TO_DEVICE = 1 };

void aero_query_eeprom(uint8_t* rdram, recomp_context* ctx) {
    enum { SKIPPED_CHANNELS = 4, COMMAND_EEPROM = 5 };
    const gpr queue = ctx->r4;
    const gpr status = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    const gpr packet = ADD32(EEPROM_BLOCK, SKIPPED_CHANNELS);
    fill_block(rdram, EEPROM_BLOCK, BLOCK_WORDS, 0);
    const gpr end = put_bytes(rdram, packet, request_packet(COMMAND_STATUS).bytes, PACKET_SIZE);
    MEM_B(0, end) = (int8_t)END_OF_PACKETS;
    transfer_block(rdram, ctx, TO_DEVICE, EEPROM_BLOCK, queue, 0);
    MEM_B(0, LAST_COMMAND) = aero_japan ? COMMAND_EEPROM : COMMAND_STATUS;
    int32_t error = transfer_block(rdram, ctx, FROM_DEVICE, EEPROM_BLOCK, queue, 0);
    if (error == 0) {
        MEM_W(0, EEPROM_BLOCK) = 0;
        const Reply reply = read_reply(rdram, packet);
        MEM_B(STATUS_ERROR, status) = (int8_t)reply.error;
        store_identity(rdram, status, reply);
        error = MEM_BU(STATUS_ERROR, status);
    }
    ctx->r2 = error;
    ctx->r29 = caller_stack;
}

void aero_find_paks(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40, MESSAGE = 0x38, PRESENT = 0x37, STATUSES = 0x24, ATTEMPTS = 3 };
    enum { PAK_INSERTED = 1, ADDRESS_ERROR = 4 };
    const gpr queue = ctx->r4;
    const gpr found = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr message = ADD32(ctx->r29, MESSAGE);
    const gpr statuses = ADD32(ctx->r29, STATUSES);
    int32_t error = 0;
    int32_t attempts = ATTEMPTS;
    LOOKUP_FUNC(ACQUIRE_SERIAL)(rdram, ctx);
    do {
        aero_guest_call(rdram, ctx, PACK_REQUEST, COMMAND_STATUS, 0, 0, 0);
        transfer_block(rdram, ctx, TO_DEVICE, PAK_BLOCK, queue, message);
        error = transfer_block(rdram, ctx, FROM_DEVICE, PAK_BLOCK, queue, message);
        aero_guest_call(rdram, ctx, PARSE_STATUS, ADD32(ctx->r29, PRESENT), statuses, 0, 0);
        const int32_t count = MEM_BU(0, CONTROLLER_COUNT);
        int32_t checked = 0;
        while (checked < count && (MEM_BU(checked * STATUS_SIZE + STATUS_FLAGS, statuses) & ADDRESS_ERROR) != 0) {
            ++checked;
        }
        attempts = checked == count ? 0 : attempts - 1;
    } while (attempts > 0);
    uint8_t inserted = 0;
    for (int32_t i = 0; i < MEM_BU(0, CONTROLLER_COUNT); ++i) {
        const gpr status = ADD32(statuses, i * STATUS_SIZE);
        if (MEM_BU(STATUS_ERROR, status) == 0 && (MEM_BU(STATUS_FLAGS, status) & PAK_INSERTED) != 0) {
            inserted |= (uint8_t)(1u << (i & 31));
        }
    }
    LOOKUP_FUNC(RELEASE_SERIAL)(rdram, ctx);
    MEM_B(0, found) = (int8_t)inserted;
    ctx->r2 = error;
    ctx->r29 = caller_stack;
}

enum { PAK_FRAME = 0x48, PAK_PACKET = 0x1C, PAK_ADDRESS = 4, PAK_DATA = 6, PAK_DATA_CHECKSUM = 0x26 };

static gpr skip_channels(uint8_t* rdram, gpr block, int32_t channels) {
    for (int32_t i = 0; i < channels; ++i) MEM_B(i, block) = 0;
    return channels > 0 ? ADD32(block, channels) : block;
}

static gpr begin_pak_packet(uint8_t* rdram, recomp_context* ctx, uint8_t command, uint16_t address) {
    const int reading = command == COMMAND_READ_PAK;
    const uint8_t header[] = {PADDING, reading ? 3 : PAK_DATA_SIZE + 3, reading ? PAK_DATA_SIZE + 1 : 1, command};
    const gpr packet = ADD32(ctx->r29, PAK_PACKET);
    put_bytes(rdram, packet, header, sizeof(header));
    const gpr checksum = aero_guest_result(rdram, ctx, ADDRESS_CHECKSUM, address, 0, 0, 0);
    MEM_B(PAK_DATA_CHECKSUM, packet) = (int8_t)PADDING;
    MEM_H(PAK_ADDRESS, packet) = (int16_t)(checksum | (uint32_t)address << PAK_ADDRESS_SHIFT);
    return packet;
}

static void put_pak_packet(uint8_t* rdram, gpr block, int32_t channel, gpr packet) {
    const gpr target = skip_channels(rdram, block, channel);
    for (int32_t i = 0; i < PAK_PACKET_SIZE; ++i) MEM_B(i, target) = MEM_B(i, packet);
    MEM_B(PAK_PACKET_SIZE, target) = (int8_t)END_OF_PACKETS;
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
    const gpr packet = begin_pak_packet(rdram, ctx, COMMAND_WRITE_PAK, write.address);
    for (int32_t i = 0; i < PAK_DATA_SIZE; ++i) MEM_B(PAK_DATA + i, packet) = MEM_B(i, write.data);
    put_pak_packet(rdram, write.block, write.channel, packet);
    ctx->r29 = caller_stack;
}

void aero_pack_pak_read(uint8_t* rdram, recomp_context* ctx) {
    const int32_t channel = (int32_t)ctx->r4;
    const uint16_t address = (uint16_t)ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, PAK_FRAME);
    begin_pak_block(rdram);
    const gpr packet = begin_pak_packet(rdram, ctx, COMMAND_READ_PAK, address);
    for (int32_t i = 0; i < PAK_DATA_SIZE; ++i) MEM_B(PAK_DATA + i, packet) = (int8_t)PADDING;
    put_pak_packet(rdram, PAK_BLOCK, channel, packet);
    ctx->r29 = caller_stack;
}

void aero_pack_channel_status(uint8_t* rdram, recomp_context* ctx) {
    static const uint8_t k_packet[] = {1, 3, COMMAND_STATUS, 0xFF, 0xFF, 0xFF};
    MEM_B(0, LAST_COMMAND) = COMMAND_STATUS;
    MEM_W(BLOCK_STATUS, PAK_BLOCK) = 1;
    const gpr target = skip_channels(rdram, PAK_BLOCK, (int32_t)ctx->r4);
    MEM_B(0, put_bytes(rdram, target, k_packet, sizeof(k_packet))) = (int8_t)END_OF_PACKETS;
}

void aero_parse_channel_status(uint8_t* rdram, recomp_context* ctx) {
    const int32_t channel = (int32_t)ctx->r4;
    parse_reply(rdram, ADD32(PAK_BLOCK, (channel > 0 ? channel : 0) - 1), ctx->r5);
}

void aero_pack_pak_write(uint8_t* rdram, recomp_context* ctx) {
    begin_pak_block(rdram);
    pack_pak_write(rdram, ctx, pak_write_arguments(ctx, PAK_BLOCK));
}

static PakWrite take_register_arguments(uint8_t* rdram, recomp_context* ctx) {
    const PakWrite write = {ctx->r5, ctx->r17, (int32_t)ctx->r18, (uint16_t)ctx->r19};
    MEM_W(4, ctx->r29) = (int32_t)ctx->r19;
    ctx->r16 = ADD32(write.block, (write.channel > 0 ? write.channel : 0) + PAK_PACKET_SIZE);
    ctx->r17 = ADD32(write.data, PAK_DATA_SIZE);
    ctx->r19 = write.address;
    return write;
}

void aero_pack_pak_write_block(uint8_t* rdram, recomp_context* ctx) {
    const PakWrite write = aero_japan ? take_register_arguments(rdram, ctx) : pak_write_arguments(ctx, ctx->r7);
    fill_block(rdram, write.block, BLOCK_WORDS, 0);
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
    for (int32_t i = 0; i <= PAK_DATA_SIZE; ++i) {
        for (int bit = 7; bit >= 0; --bit) {
            const uint8_t feedback = (checksum & CARRY) != 0 ? POLYNOMIAL : 0;
            const int input = i < PAK_DATA_SIZE && (MEM_BU(i, ctx->r4) >> bit & 1) != 0;
            checksum = (uint8_t)(checksum << 1 | input) ^ feedback;
        }
    }
    ctx->r2 = checksum;
}

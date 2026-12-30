#include "sdk/sdk_kernel.h"

enum {
    PI_RDRAM = 0x00,
    PI_DEVICE = 0x04,
    PI_TO_DEVICE = 0x08,
    PI_TO_RDRAM = 0x0C,
    PI_STATUS = 0x10,
    PI_FIRST_DOMAIN = 0x14,
    PI_SECOND_DOMAIN = 0x24,
    DOMAIN_LATENCY = 0x00,
    DOMAIN_PULSE = 0x04,
    DOMAIN_PAGE_SIZE = 0x08,
    DOMAIN_RELEASE = 0x0C,

    ERROR_NONE = 0,
    ERROR_RESET = 4,
    ERROR_NOT_READY = 0x16,
    ERROR_UNREADABLE = 0x17,
    ERROR_SECTOR_COUNT = 0x18,
    ERROR_DMA_ACTIVE = 0x1D,
};

static void store_word(uint8_t* rdram, gpr address, int32_t value) { POINTEE_W(address) = value; }

static void wait_for_cartridge(uint8_t* rdram) {
    while (MEM_W(PI_STATUS, PI_REGISTERS) & PI_BUSY) {}
}

static void allow_transfer_interrupt(uint8_t* rdram) {
    GLOBAL_W(INTERRUPT_MASK) = GLOBAL_W(INTERRUPT_MASK) | INTERRUPT_PI;
}

typedef struct {
    gpr base;
    uint32_t offset;
} DeviceAddress;

static gpr start_transfer(uint8_t* rdram, recomp_context* ctx, gpr direction, DeviceAddress device, gpr buffer,
                          int32_t size) {
    enum { PHYSICAL_ADDRESS_MASK = 0x1FFFFFFF };
    ctx->r4 = buffer;
    LOOKUP_FUNC(AERO_ENTRY(osVirtualToPhysical))(rdram, ctx);
    MEM_W(PI_RDRAM, PI_REGISTERS) = (int32_t)ctx->r2;
    store_word(rdram, ADD32(PI_REGISTERS, PI_DEVICE), (POINTEE_W(device.base) | device.offset) & PHYSICAL_ADDRESS_MASK);
    if (direction != DEVICE_READ && direction != DEVICE_WRITE) return DEVICE_FAILED;
    MEM_W(direction == DEVICE_READ ? PI_TO_RDRAM : PI_TO_DEVICE, PI_REGISTERS) = size - 1;
    return 0;
}

void aero_start_cartridge_dma(uint8_t* rdram, recomp_context* ctx) {
    const gpr direction = ctx->r4;
    const DeviceAddress device = {CARTRIDGE_BASE, (uint32_t)ctx->r5};
    const int32_t size = (int32_t)ctx->r7;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    wait_for_cartridge(rdram);
    ctx->r2 = start_transfer(rdram, ctx, direction, device, ctx->r6, size);
    ctx->r29 = caller_stack;
}

static void set_changed_timing(uint8_t* rdram, gpr device, gpr active, int32_t field, int32_t timing) {
    const uint8_t wanted = MEM_BU(field, device);
    if (MEM_BU(field, active) != wanted) MEM_W(timing, PI_REGISTERS) = wanted;
}

static void select_device(uint8_t* rdram, gpr device) {
    enum { SLOT_SIZE = 4 };
    const uint8_t domain = MEM_BU(DEVICE_DOMAIN, device);
    const gpr slot = ADD32(ACTIVE_DEVICES, domain * SLOT_SIZE);
    const gpr active = POINTEE_W(slot);
    const int32_t timing = domain == 0 ? PI_FIRST_DOMAIN : PI_SECOND_DOMAIN;
    if (active == device) return;
    set_changed_timing(rdram, device, active, DEVICE_LATENCY, timing + DOMAIN_LATENCY);
    set_changed_timing(rdram, device, active, DEVICE_PAGE_SIZE, timing + DOMAIN_PAGE_SIZE);
    set_changed_timing(rdram, device, active, DEVICE_RELEASE, timing + DOMAIN_RELEASE);
    set_changed_timing(rdram, device, active, DEVICE_PULSE, timing + DOMAIN_PULSE);
    POINTEE_W(slot) = (int32_t)device;
}

typedef struct {
    gpr device;
    gpr direction;
    uint32_t offset;
    gpr buffer;
    int32_t size;
} DeviceTransfer;

static gpr transfer_from_device(uint8_t* rdram, recomp_context* ctx, DeviceTransfer transfer) {
    wait_for_cartridge(rdram);
    if (!aero_japan) select_device(rdram, transfer.device);
    const DeviceAddress address = {ADD32(transfer.device, DEVICE_BASE), transfer.offset};
    return start_transfer(rdram, ctx, transfer.direction, address, transfer.buffer, transfer.size);
}

void aero_start_device_dma(uint8_t* rdram, recomp_context* ctx) {
    const DeviceTransfer transfer = {ctx->r4, ctx->r5, (uint32_t)ctx->r6, ctx->r7, MEM_W(STACK_ARGUMENT(4), ctx->r29)};
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x30, 0x28));
    ctx->r2 = transfer_from_device(rdram, ctx, transfer);
    ctx->r29 = caller_stack;
}

static gpr select_device_word(uint8_t* rdram, gpr device, uint32_t offset) {
    wait_for_cartridge(rdram);
    if (!aero_japan) select_device(rdram, device);
    return uncached_address(MEM_W(DEVICE_BASE, device) | offset);
}

static void write_device_word(uint8_t* rdram, gpr device, uint32_t offset, int32_t value) {
    const gpr address = select_device_word(rdram, device, offset);
    POINTEE_W(address) = value;
}

static void read_device_word(uint8_t* rdram, gpr device, uint32_t offset, gpr target) {
    const gpr address = select_device_word(rdram, device, offset);
    const int32_t value = POINTEE_W(address);
    POINTEE_W(target) = value;
}

void aero_write_device_word(uint8_t* rdram, recomp_context* ctx) {
    write_device_word(rdram, ctx->r4, (uint32_t)ctx->r5, (int32_t)ctx->r6);
    ctx->r2 = 0;
}

void aero_read_device_word(uint8_t* rdram, recomp_context* ctx) {
    read_device_word(rdram, ctx->r4, (uint32_t)ctx->r5, ctx->r6);
    ctx->r2 = 0;
}

static void read_cartridge_word(uint8_t* rdram, uint32_t offset, gpr target) {
    wait_for_cartridge(rdram);
    const int32_t value = POINTEE_W(uncached_address(GLOBAL_W(CARTRIDGE_BASE) | offset));
    POINTEE_W(target) = value;
}

void aero_read_cartridge_word(uint8_t* rdram, recomp_context* ctx) {
    read_cartridge_word(rdram, (uint32_t)ctx->r4, ctx->r5);
    ctx->r2 = 0;
}

static void register_device(uint8_t* rdram, recomp_context* ctx, gpr device) {
    if (!aero_japan) MEM_W(DEVICE_SPEED, device) = 0;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_clear_memory), ADD32(device, DEVICE_TRANSFER),
                    aero_japan ? EARLY_TRANSFER_SIZE : TRANSFER_SIZE, ctx->r6, ctx->r7);
    LOOKUP_FUNC(AERO_ENTRY(aero_disable_interrupts))(rdram, ctx);
    ctx->r4 = ctx->r2;
    MEM_W(DEVICE_NEXT, device) = GLOBAL_W(DEVICE_LIST);
    GLOBAL_W(DEVICE_LIST) = (int32_t)device;
    if (device == DISK_DEVICE) GLOBAL_W(CURRENT_DISK) = (int32_t)device;
    LOOKUP_FUNC(AERO_ENTRY(aero_restore_interrupts))(rdram, ctx);
    ctx->r2 = device;
}

void aero_open_cartridge_device(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20, HEADER = 0x1C };
    const int32_t base = (int32_t)CARTRIDGE_ROM;
    const gpr device = CARTRIDGE_DEVICE;
    if (MEM_W(DEVICE_BASE, device) == base) {
        ctx->r2 = device;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr header = ADD32(ctx->r29, HEADER);
    MEM_B(DEVICE_TYPE, device) = DEVICE_TYPE_CARTRIDGE;
    MEM_W(DEVICE_BASE, device) = base;
    read_cartridge_word(rdram, 0, header);
    const uint32_t timing = POINTEE_W(header);
    MEM_B(DEVICE_LATENCY, device) = (int8_t)timing;
    MEM_B(DEVICE_PULSE, device) = (int8_t)(timing >> 8);
    MEM_B(DEVICE_PAGE_SIZE, device) = timing >> 16 & 0xF;
    MEM_B(DEVICE_RELEASE, device) = timing >> 20 & 0xF;
    MEM_B(DEVICE_DOMAIN, device) = 0;
    register_device(rdram, ctx, device);
    ctx->r29 = caller_stack;
}

void aero_open_disk_device(uint8_t* rdram, recomp_context* ctx) {
    enum { LATENCY = 3, PULSE = 6, PAGE_SIZE = 6, RELEASE = 2 };
    const gpr device = DISK_DEVICE;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    MEM_B(DEVICE_TYPE, device) = DEVICE_TYPE_DISK;
    MEM_W(DEVICE_BASE, device) = (int32_t)DISK_REGISTERS;
    MEM_B(DEVICE_LATENCY, device) = LATENCY;
    MEM_B(DEVICE_PULSE, device) = PULSE;
    MEM_B(DEVICE_PAGE_SIZE, device) = PAGE_SIZE;
    MEM_B(DEVICE_RELEASE, device) = RELEASE;
    if (!aero_japan) MEM_B(DEVICE_DOMAIN, device) = 1;
    MEM_W(PI_SECOND_DOMAIN + DOMAIN_LATENCY, PI_REGISTERS) = LATENCY;
    MEM_W(PI_SECOND_DOMAIN + DOMAIN_PULSE, PI_REGISTERS) = PULSE;
    MEM_W(PI_SECOND_DOMAIN + DOMAIN_PAGE_SIZE, PI_REGISTERS) = PAGE_SIZE;
    MEM_W(PI_SECOND_DOMAIN + DOMAIN_RELEASE, PI_REGISTERS) = RELEASE;
    register_device(rdram, ctx, device);
    ctx->r29 = caller_stack;
}

static void post_cartridge_event(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = MEM_W(EVENT_QUEUE, CARTRIDGE_EVENT);
    if (queue == 0) return;
    const int32_t count = MEM_W(QUEUE_COUNT, queue);
    const int32_t capacity = MEM_W(QUEUE_CAPACITY, queue);
    if (count >= capacity) return;
    const uint32_t first = MEM_W(QUEUE_FIRST, queue);
    if (capacity == 0) do_break((uint32_t)POST_EVENT_ZERO_TRAP);
    const int32_t last = (int32_t)(first + (uint32_t)count);
    if (capacity == -1 && last == INT32_MIN) do_break((uint32_t)POST_EVENT_OVERFLOW_TRAP);
    const int32_t slot = capacity == -1 ? 0 : last % capacity;
    POINTEE_W(ADD32(MEM_W(QUEUE_MESSAGES, queue), slot * QUEUE_MESSAGE_SIZE)) = MEM_W(EVENT_MESSAGE, CARTRIDGE_EVENT);
    MEM_W(QUEUE_COUNT, queue) = MEM_W(QUEUE_COUNT, queue) + 1;
    if (MEM_W(THREAD_NEXT, MEM_W(QUEUE_RECEIVERS, queue)) == 0) return;
    ctx->r4 = queue;
    LOOKUP_FUNC(AERO_ENTRY(aero_pop_thread))(rdram, ctx);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_enqueue_thread), RUN_QUEUE, ctx->r2, ctx->r6, ctx->r7);
}

void aero_post_cartridge_event(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    post_cartridge_event(rdram, ctx);
    ctx->r29 = caller_stack;
}

static void finish_disk_transfer(uint8_t* rdram) {
    MEM_W(PI_STATUS, PI_REGISTERS) = PI_CLEAR_INTERRUPT;
    allow_transfer_interrupt(rdram);
}

static void reset_disk_transfer(uint8_t* rdram, recomp_context* ctx) {
    const gpr transfer = ADD32(GLOBAL_W(CURRENT_DISK), DEVICE_TRANSFER);
    wait_for_cartridge(rdram);
    store_word(rdram, DISK_BUFFER_CONTROL, MEM_W(TRANSFER_CONTROL, transfer) | DISK_CONTROL_RESET);
    wait_for_cartridge(rdram);
    store_word(rdram, DISK_BUFFER_CONTROL, MEM_W(TRANSFER_CONTROL, transfer));
    aero_post_cartridge_event(rdram, ctx);
    finish_disk_transfer(rdram);
}

void aero_reset_disk_transfer(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    reset_disk_transfer(rdram, ctx);
    ctx->r29 = caller_stack;
}

static void fail_block(uint8_t* rdram, recomp_context* ctx, gpr block, int32_t error) {
    MEM_W(BLOCK_ERROR, block) = error;
    aero_reset_disk_transfer(rdram, ctx);
}

static void transfer_sector(uint8_t* rdram, recomp_context* ctx, gpr block, gpr direction) {
    transfer_from_device(rdram, ctx, (DeviceTransfer){GLOBAL_W(CURRENT_DISK), direction, DISK_SECTOR_BUFFER,
                                                      MEM_W(BLOCK_BUFFER, block), MEM_W(BLOCK_SECTOR_SIZE, block)});
}

static void advance_block_buffer(uint8_t* rdram, gpr block) {
    MEM_W(BLOCK_BUFFER, block) = (int32_t)ADD32(MEM_W(BLOCK_BUFFER, block), MEM_W(BLOCK_SECTOR_SIZE, block));
}

static void write_next_sector(uint8_t* rdram, recomp_context* ctx, gpr transfer, gpr block, int32_t status) {
    if (status & DISK_STATUS_DATA_REQUEST) {
        advance_block_buffer(rdram, block);
        MEM_W(TRANSFER_SECTOR, transfer) = MEM_W(TRANSFER_SECTOR, transfer) + 1;
        transfer_sector(rdram, ctx, block, DEVICE_WRITE);
        return;
    }
    const int32_t sectors_sent = S32((uint32_t)MEM_W(TRANSFER_SECTOR, transfer) + 1);
    if (sectors_sent != MEM_HU(TRANSFER_MODE, transfer) * DISK_BLOCK_SECTORS) {
        fail_block(rdram, ctx, block, ERROR_SECTOR_COUNT);
        return;
    }
    finish_disk_transfer(rdram);
    MEM_W(BLOCK_ERROR, block) = ERROR_NONE;
    aero_post_cartridge_event(rdram, ctx);
}

static int note_bad_sector(uint8_t* rdram, gpr transfer, gpr block) {
    const int32_t control = GLOBAL_W(DISK_BUFFER_CONTROL);
    const int uncorrected = (control & DISK_CONTROL_SINGLE_ERROR) && (control & DISK_CONTROL_DOUBLE_ERROR);
    if (!uncorrected && !(control & DISK_CONTROL_MICRO_ERROR)) return 1;
    const uint32_t bad = MEM_W(BLOCK_BAD_SECTORS, block);
    if (bad < DISK_BAD_SECTOR_LIMIT) {
        MEM_W(BLOCK_BAD_LIST, ADD32(block, bad * BAD_SECTOR_ENTRY_SIZE)) = MEM_W(TRANSFER_SECTOR, transfer) + 1;
    } else if (MEM_HU(TRANSFER_MODE, transfer) != DISK_MODE_SECTORS ||
               MEM_W(TRANSFER_SECTOR, transfer) >= DISK_BLOCK_SECTORS - 2) {
        return 0;
    }
    MEM_W(BLOCK_BAD_SECTORS, block) = MEM_W(BLOCK_BAD_SECTORS, block) + 1;
    return 1;
}

static void read_correction_data(uint8_t* rdram, recomp_context* ctx, gpr transfer, gpr block) {
    if (MEM_W(TRANSFER_SECTOR, transfer) != DISK_LAST_READ_SECTOR) fail_block(rdram, ctx, block, ERROR_SECTOR_COUNT);
    if (MEM_HU(TRANSFER_MODE, transfer) == DISK_MODE_TWO_BLOCKS && MEM_HU(TRANSFER_BLOCK, transfer) == 0) {
        const gpr second = ADD32(transfer, TRANSFER_BLOCKS + BLOCK_SIZE);
        MEM_H(TRANSFER_BLOCK, transfer) = 1;
        MEM_W(TRANSFER_SECTOR, transfer) = -1;
        MEM_W(BLOCK_BUFFER, second) = (int32_t)SUB32(MEM_W(BLOCK_BUFFER, second), MEM_W(BLOCK_SECTOR_SIZE, second));
        MEM_W(BLOCK_ERROR, block) = ERROR_NOT_READY;
    } else {
        finish_disk_transfer(rdram);
        MEM_W(TRANSFER_COMMAND, transfer) = DISK_COMMAND_FINISHED;
        MEM_W(BLOCK_ERROR, block) = ERROR_NONE;
    }
    const int32_t size = (int32_t)((uint32_t)MEM_W(BLOCK_SECTOR_SIZE, block) * DISK_CORRECTION_SECTORS);
    transfer_from_device(rdram, ctx, (DeviceTransfer){GLOBAL_W(CURRENT_DISK), DEVICE_READ, DISK_CORRECTION_BUFFER,
                                                      MEM_W(BLOCK_CORRECTION, block), size});
}

static int finish_first_block(uint8_t* rdram, recomp_context* ctx, gpr transfer) {
    const gpr first = ADD32(transfer, TRANSFER_BLOCKS);
    if (MEM_W(BLOCK_BAD_SECTORS, first) == 0) {
        const gpr correction = MEM_W(BLOCK_CORRECTION, first);
        if ((ELEMENT_W(correction, 0) | ELEMENT_W(correction, 1) | ELEMENT_W(correction, 2) |
             ELEMENT_W(correction, 3)) != 0) {
            fail_block(rdram, ctx, first, ERROR_SECTOR_COUNT);
            return 0;
        }
    }
    MEM_W(BLOCK_ERROR, first) = ERROR_NONE;
    aero_post_cartridge_event(rdram, ctx);
    return 1;
}

static void read_next_sector(uint8_t* rdram, recomp_context* ctx, gpr transfer, gpr block, int32_t status) {
    if (MEM_HU(TRANSFER_MODE, transfer) == DISK_MODE_SECTORS) {
        if ((int32_t)ADD32(MEM_W(BLOCK_BAD_SECTORS, block), DISK_CORRECTION_LAG) < MEM_W(TRANSFER_SECTOR, transfer)) {
            fail_block(rdram, ctx, block, ERROR_NONE);
            return;
        }
        if (!(status & DISK_STATUS_DATA_REQUEST)) {
            fail_block(rdram, ctx, block, ERROR_UNREADABLE);
            return;
        }
    } else {
        advance_block_buffer(rdram, block);
    }
    if (!note_bad_sector(rdram, transfer, block)) {
        fail_block(rdram, ctx, block, ERROR_UNREADABLE);
        return;
    }
    if (status & DISK_STATUS_CORRECTION) {
        read_correction_data(rdram, ctx, transfer, block);
        return;
    }
    const int second_started = MEM_W(TRANSFER_SECTOR, transfer) == -1 &&
                               MEM_HU(TRANSFER_MODE, transfer) == DISK_MODE_TWO_BLOCKS &&
                               MEM_HU(TRANSFER_BLOCK, transfer) == 1;
    if (second_started && !finish_first_block(rdram, ctx, transfer)) return;
    MEM_W(TRANSFER_SECTOR, transfer) = MEM_W(TRANSFER_SECTOR, transfer) + 1;
    const int past_end = MEM_W(TRANSFER_SECTOR, transfer) >= DISK_BLOCK_SECTORS;
    if (past_end != !(status & DISK_STATUS_DATA_REQUEST)) {
        fail_block(rdram, ctx, block, ERROR_SECTOR_COUNT);
        return;
    }
    if (past_end) return;
    transfer_sector(rdram, ctx, block, DEVICE_READ);
    MEM_W(BLOCK_ERROR, block) = ERROR_NONE;
}

static int32_t read_disk_status(uint8_t* rdram) {
    wait_for_cartridge(rdram);
    return GLOBAL_W(DISK_STATUS);
}

static int handle_disk_interrupt(uint8_t* rdram, recomp_context* ctx) {
    enum { CARTRIDGE_INTERRUPT_LINE = 0x800 };
    const gpr transfer = ADD32(GLOBAL_W(CURRENT_DISK), DEVICE_TRANSFER);
    const gpr block = ADD32(transfer, TRANSFER_BLOCKS + MEM_HU(TRANSFER_BLOCK, transfer) * BLOCK_SIZE);
    if (MEM_W(PI_STATUS, PI_REGISTERS) & PI_DMA_BUSY) {
        GLOBAL_W(INTERRUPT_MASK) = GLOBAL_W(INTERRUPT_MASK) & ~CARTRIDGE_INTERRUPT_LINE;
        MEM_W(BLOCK_ERROR, block) = ERROR_DMA_ACTIVE;
        aero_post_cartridge_event(rdram, ctx);
        return 1;
    }
    const int32_t status = read_disk_status(rdram);
    if (status & DISK_STATUS_MECHANISM) {
        wait_for_cartridge(rdram);
        store_word(rdram, DISK_BUFFER_CONTROL, MEM_W(TRANSFER_CONTROL, transfer) | DISK_CONTROL_ACKNOWLEDGE_MECHANISM);
        MEM_W(BLOCK_ERROR, block) = ERROR_NONE;
        return 0;
    }
    const int32_t command = MEM_W(TRANSFER_COMMAND, transfer);
    if (command == DISK_COMMAND_FINISHED) return 1;
    if (status & DISK_STATUS_BUFFER_ERROR) {
        read_disk_status(rdram);
        MEM_W(BLOCK_ERROR, block) = ERROR_NOT_READY;
        aero_post_cartridge_event(rdram, ctx);
        finish_disk_transfer(rdram);
    } else if (command == DISK_COMMAND_WRITE) {
        write_next_sector(rdram, ctx, transfer, block, status);
    } else if (command == DISK_COMMAND_READ) {
        read_next_sector(rdram, ctx, transfer, block, status);
    } else {
        fail_block(rdram, ctx, block, ERROR_RESET);
    }
    return 1;
}

void aero_handle_disk_interrupt(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    ctx->r2 = handle_disk_interrupt(rdram, ctx);
    ctx->r29 = caller_stack;
}

enum {
    MANAGER_FRAME = 0x48,
    FRAME_STATUS = 0x24,
    FRAME_ACCESS = 0x3C,
    FRAME_DONE = 0x40,
    FRAME_REQUEST = 0x44,
};

typedef struct {
    int32_t control;
    int32_t blocks;
    int32_t block_size;
    int32_t buffer;
    int32_t sector_size;
    int32_t double_pending;
} DiskLayout;

static DiskLayout disk_layout(void) {
    return aero_japan ? (DiskLayout){EARLY_TRANSFER_CONTROL, EARLY_TRANSFER_BLOCKS, EARLY_BLOCK_SIZE,
                                     EARLY_BLOCK_BUFFER, EARLY_BLOCK_SECTOR_SIZE, EARLY_TRANSFER_ERROR}
                      : (DiskLayout){TRANSFER_CONTROL, TRANSFER_BLOCKS, BLOCK_SIZE, BLOCK_BUFFER, BLOCK_SECTOR_SIZE,
                                     TRANSFER_BLOCKS + BLOCK_ERROR};
}

static void wait_for_message(uint8_t* rdram, recomp_context* ctx, gpr queue, int32_t slot) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(osRecvMesg), queue, ADD32(ctx->r29, slot), OS_MESG_BLOCK, ctx->r7);
}

static void send_reply(uint8_t* rdram, recomp_context* ctx, gpr request) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(osSendMesg), MEM_W(REQUEST_REPLY_QUEUE, request), request, OS_MESG_NOBLOCK,
                    ctx->r7);
}

static void release_access(uint8_t* rdram, recomp_context* ctx, gpr manager) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(osSendMesg), MEM_W(MANAGER_ACCESS_QUEUE, manager), 0, OS_MESG_NOBLOCK,
                    ctx->r7);
}

static gpr current_request(uint8_t* rdram, recomp_context* ctx) { return MEM_W(FRAME_REQUEST, ctx->r29); }

static gpr request_device(uint8_t* rdram, recomp_context* ctx) {
    return MEM_W(REQUEST_DEVICE, current_request(rdram, ctx));
}

static void recover_disk(uint8_t* rdram, recomp_context* ctx) {
    const gpr transfer = ADD32(request_device(rdram, ctx), DEVICE_TRANSFER);
    const gpr block = ADD32(transfer, TRANSFER_BLOCKS + MEM_HU(TRANSFER_BLOCK, transfer) * BLOCK_SIZE);
    if (MEM_W(BLOCK_ERROR, block) != ERROR_DMA_ACTIVE) return;
    const gpr status = ADD32(ctx->r29, FRAME_STATUS);
    write_device_word(rdram, request_device(rdram, ctx), DISK_CONTROL_ADDRESS,
                      MEM_W(TRANSFER_CONTROL, transfer) | DISK_CONTROL_RESET);
    write_device_word(rdram, request_device(rdram, ctx), DISK_CONTROL_ADDRESS, MEM_W(TRANSFER_CONTROL, transfer));
    read_device_word(rdram, request_device(rdram, ctx), DISK_STATUS_ADDRESS, status);
    if (POINTEE_W(status) & DISK_STATUS_MECHANISM) {
        write_device_word(rdram, request_device(rdram, ctx), DISK_CONTROL_ADDRESS,
                          MEM_W(TRANSFER_CONTROL, transfer) | DISK_CONTROL_ACKNOWLEDGE_MECHANISM);
    }
    MEM_W(BLOCK_ERROR, block) = ERROR_RESET;
    MEM_W(PI_STATUS, PI_REGISTERS) = PI_CLEAR_INTERRUPT;
    ctx->r4 = INTERRUPT_CARTRIDGE | INTERRUPT_PI;
    LOOKUP_FUNC(AERO_ENTRY_US(aero_enable_interrupt_sources))(rdram, ctx);
}

static void run_disk_request(uint8_t* rdram, recomp_context* ctx, gpr manager) {
    const DiskLayout layout = disk_layout();
    const gpr transfer = ADD32(request_device(rdram, ctx), DEVICE_TRANSFER);
    const gpr block = ADD32(transfer, layout.blocks + MEM_HU(TRANSFER_BLOCK, transfer) * layout.block_size);
    MEM_W(TRANSFER_SECTOR, transfer) = -1;
    if (MEM_HU(TRANSFER_MODE, transfer) != DISK_MODE_SECTORS) {
        MEM_W(layout.buffer, block) = (int32_t)SUB32(MEM_W(layout.buffer, block), MEM_W(layout.sector_size, block));
    }
    int two_replies = MEM_HU(TRANSFER_MODE, transfer) == DISK_MODE_TWO_BLOCKS &&
                      MEM_W(DEVICE_TRANSFER + TRANSFER_COMMAND, request_device(rdram, ctx)) == DISK_COMMAND_READ;
    wait_for_message(rdram, ctx, MEM_W(MANAGER_ACCESS_QUEUE, manager), FRAME_ACCESS);
    ctx->r4 = INTERRUPT_PI;
    LOOKUP_FUNC(AERO_ENTRY(aero_disable_interrupt_sources))(rdram, ctx);
    write_device_word(rdram, request_device(rdram, ctx), DISK_CONTROL_ADDRESS,
                      MEM_W(layout.control, transfer) | DISK_CONTROL_START);
    for (;;) {
        wait_for_message(rdram, ctx, MEM_W(MANAGER_EVENT_QUEUE, manager), FRAME_DONE);
        if (!aero_japan) recover_disk(rdram, ctx);
        send_reply(rdram, ctx, current_request(rdram, ctx));
        if (!two_replies || MEM_W(DEVICE_TRANSFER + layout.double_pending, request_device(rdram, ctx)) != 0) break;
        two_replies = 0;
    }
    release_access(rdram, ctx, manager);
    if (MEM_HU(DEVICE_TRANSFER + TRANSFER_BLOCK, request_device(rdram, ctx)) == 1)
        LOOKUP_FUNC(AERO_ENTRY(aero_yield_thread))(rdram, ctx);
}

static gpr start_cartridge_request(uint8_t* rdram, recomp_context* ctx, gpr manager, gpr direction) {
    wait_for_message(rdram, ctx, MEM_W(MANAGER_ACCESS_QUEUE, manager), FRAME_ACCESS);
    const gpr request = current_request(rdram, ctx);
    const gpr start = MEM_W(MANAGER_CARTRIDGE_DMA, manager);
    return aero_guest_result(rdram, ctx, (uint32_t)start, direction, MEM_W(REQUEST_DEVICE_ADDRESS, request),
                             MEM_W(REQUEST_MEMORY, request), MEM_W(REQUEST_SIZE, request));
}

static gpr start_device_request(uint8_t* rdram, recomp_context* ctx, gpr manager, gpr direction) {
    wait_for_message(rdram, ctx, MEM_W(MANAGER_ACCESS_QUEUE, manager), FRAME_ACCESS);
    const gpr request = current_request(rdram, ctx);
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = MEM_W(REQUEST_SIZE, request);
    const gpr start = MEM_W(MANAGER_DEVICE_DMA, manager);
    return aero_guest_result(rdram, ctx, (uint32_t)start, MEM_W(REQUEST_DEVICE, request), direction,
                             MEM_W(REQUEST_DEVICE_ADDRESS, request), MEM_W(REQUEST_MEMORY, request));
}

static gpr start_request(uint8_t* rdram, recomp_context* ctx, gpr manager) {
    const gpr request = current_request(rdram, ctx);
    switch (MEM_HU(REQUEST_TYPE, request)) {
        case REQUEST_CARTRIDGE_READ: return start_cartridge_request(rdram, ctx, manager, DEVICE_READ);
        case REQUEST_CARTRIDGE_WRITE: return start_cartridge_request(rdram, ctx, manager, DEVICE_WRITE);
        case REQUEST_DEVICE_READ: return start_device_request(rdram, ctx, manager, DEVICE_READ);
        case REQUEST_DEVICE_WRITE: return start_device_request(rdram, ctx, manager, DEVICE_WRITE);
        case REQUEST_LOOPBACK: send_reply(rdram, ctx, request); return DEVICE_FAILED;
        default: return DEVICE_FAILED;
    }
}

static int is_disk_request(uint8_t* rdram, gpr request) {
    const gpr device = MEM_W(REQUEST_DEVICE, request);
    if (device == 0 || MEM_BU(DEVICE_TYPE, device) != DEVICE_TYPE_DISK) return 0;
    return (uint32_t)MEM_W(DEVICE_TRANSFER + TRANSFER_COMMAND, device) <= DISK_COMMAND_WRITE;
}

void aero_run_cartridge_manager(uint8_t* rdram, recomp_context* ctx) {
    const gpr manager = ctx->r4;
    aero_guest_enter(ctx, MANAGER_FRAME);
    MEM_W(FRAME_REQUEST, ctx->r29) = 0;
    for (;;) {
        wait_for_message(rdram, ctx, MEM_W(MANAGER_COMMAND_QUEUE, manager), FRAME_REQUEST);
        if (is_disk_request(rdram, current_request(rdram, ctx))) {
            run_disk_request(rdram, ctx, manager);
            continue;
        }
        if (start_request(rdram, ctx, manager) != 0) continue;
        wait_for_message(rdram, ctx, MEM_W(MANAGER_EVENT_QUEUE, manager), FRAME_DONE);
        send_reply(rdram, ctx, current_request(rdram, ctx));
        release_access(rdram, ctx, manager);
    }
}

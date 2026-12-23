#include "aero_guest_sdk.h"

#define DISABLE_INTERRUPTS  AERO_ADDR(0x80070860u, 0x80070A40u)
#define RESTORE_INTERRUPTS  AERO_ADDR(0x80070880u, 0x80070A60u)
#define CLEAR_MEMORY        AERO_ADDR(0x8006C4A0u, 0x8006D260u)
#define POP_THREAD          AERO_ADDR(0x80071014u, 0x800711E4u)
#define ENQUEUE_THREAD      AERO_ADDR(0x80070FCCu, 0x8007119Cu)
#define YIELD_THREAD        AERO_ADDR(0x8007BC20u, 0x8007B480u)
#define DISABLE_SOURCES     AERO_ADDR(0x8007B840u, 0x8007B3D0u)
#define ENABLE_SOURCES      0x8007BBD0u

#define CARTRIDGE_BASE      AERO_GUEST(0x80000308u, 0x80000308u)
#define INTERRUPT_MASK      AERO_GUEST(0x80094830u, 0x800915CCu)
#define DEVICE_LIST         AERO_GUEST(0x8009485Cu, 0x8009233Cu)
#define ACTIVE_DEVICES      AERO_GUEST(0x80094860u, 0x80094860u)
#define RUN_QUEUE           AERO_GUEST(0x80094878u, 0x80092348u)
#define CARTRIDGE_EVENT     AERO_GUEST(0x801AAB50u, 0x801AAB50u)
#define CARTRIDGE_DEVICE    AERO_GUEST(0x801AD390u, 0x801AD390u)
#define DISK_DEVICE         AERO_GUEST(0x801AD410u, 0x801AB340u)
#define CURRENT_DISK        AERO_GUEST(0x801AD484u, 0x801AB3B0u)

#define PI_REGISTERS        AERO_GUEST(0xA4600000u, 0xA4600000u)
#define DISK_STATUS         AERO_GUEST(0xA5000508u, 0xA5000508u)
#define DISK_BUFFER_CONTROL AERO_GUEST(0xA5000510u, 0xA5000510u)

enum {
    DEVICE_FAILED = -1,
    DEVICE_READ = 0,
    DEVICE_WRITE = 1,

    PI_RDRAM = 0x00,
    PI_DEVICE = 0x04,
    PI_TO_DEVICE = 0x08,
    PI_TO_RDRAM = 0x0C,
    PI_STATUS = 0x10,
    PI_BUSY = 0x3,
    PI_DMA_BUSY = 0x1,
    PI_CLEAR_INTERRUPT = 0x2,

    DEVICE_NEXT = 0x00,
    DEVICE_TYPE = 0x04,
    DEVICE_LATENCY = 0x05,
    DEVICE_PAGE_SIZE = 0x06,
    DEVICE_RELEASE = 0x07,
    DEVICE_PULSE = 0x08,
    DEVICE_DOMAIN = 0x09,
    DEVICE_BASE = 0x0C,
    DEVICE_SPEED = 0x10,
    DEVICE_TRANSFER = 0x14,
    TRANSFER_STATE_SIZE = 0x60,
    EARLY_TRANSFER_STATE_SIZE = 0x5C,
    TYPE_CARTRIDGE = 0,
    TYPE_DISK = 2,

    TRANSFER_COMMAND = 0x00,
    TRANSFER_MODE = 0x04,
    TRANSFER_BLOCK = 0x06,
    TRANSFER_SECTOR = 0x08,
    TRANSFER_CONTROL = 0x10,
    TRANSFER_BLOCKS = 0x18,

    BLOCK_ERROR = 0x00,
    BLOCK_BUFFER = 0x04,
    BLOCK_CORRECTION = 0x08,
    BLOCK_SECTOR_SIZE = 0x0C,
    BLOCK_BAD_SECTORS = 0x10,
    BLOCK_BAD_LIST = 0x14,
    BLOCK_SIZE = 0x24,

    COMMAND_READ = 0,
    COMMAND_WRITE = 1,
    COMMAND_FINISHED = 2,
    MODE_TWO_BLOCKS = 2,
    MODE_SECTORS = 3,

    ERROR_NONE = 0,
    ERROR_RESET = 4,
    ERROR_NOT_READY = 0x16,
    ERROR_UNREADABLE = 0x17,
    ERROR_SECTOR_COUNT = 0x18,
    ERROR_DMA_ACTIVE = 0x1D,

    BLOCK_SECTORS = 85,
    LAST_READ_SECTOR = 0x57,
    MAX_BAD_SECTORS = 4,

    STATUS_DATA_REQUEST = 0x40000000,
    STATUS_CORRECTION = 0x10000000,
    STATUS_BUFFER_ERROR = 0x08000000,
    STATUS_MECHANISM = 0x02000000,
    CONTROL_RESET = 0x10000000,
    CONTROL_ACKNOWLEDGE = 0x01000000,
    CONTROL_MICRO_ERROR = 0x02000000,
    CONTROL_BAD_SECTOR = 0x00200000,
    CONTROL_SECTOR_CHECKED = 0x00400000,

    CARTRIDGE_INTERRUPT = 0x800,
    TRANSFER_INTERRUPT = 0x100401,
};

static void store_word(uint8_t* rdram, gpr address, int32_t value) { MEM_W(0, address) = value; }

static void wait_for_cartridge(uint8_t* rdram) {
    while (MEM_W(PI_STATUS, PI_REGISTERS) & PI_BUSY) {}
}

static void allow_transfer_interrupt(uint8_t* rdram) {
    MEM_W(0, INTERRUPT_MASK) = MEM_W(0, INTERRUPT_MASK) | TRANSFER_INTERRUPT;
}

typedef struct {
    gpr base;
    uint32_t offset;
} DeviceAddress;

static gpr start_transfer(uint8_t* rdram, recomp_context* ctx, gpr direction, DeviceAddress device, gpr buffer, int32_t size) {
    ctx->r4 = buffer;
    LOOKUP_FUNC(SDK_OS_VIRTUAL_TO_PHYSICAL)(rdram, ctx);
    MEM_W(PI_RDRAM, PI_REGISTERS) = (int32_t)ctx->r2;
    store_word(rdram, ADD32(PI_REGISTERS, PI_DEVICE), (MEM_W(0, device.base) | device.offset) & 0x1FFFFFFF);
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
    const uint8_t domain = MEM_BU(DEVICE_DOMAIN, device);
    const gpr slot = ADD32(ACTIVE_DEVICES, domain * 4);
    const gpr active = MEM_W(0, slot);
    const int32_t timing = domain == 0 ? 0x14 : 0x24;
    if (active == device) return;
    set_changed_timing(rdram, device, active, DEVICE_LATENCY, timing);
    set_changed_timing(rdram, device, active, DEVICE_PAGE_SIZE, timing + 0x8);
    set_changed_timing(rdram, device, active, DEVICE_RELEASE, timing + 0xC);
    set_changed_timing(rdram, device, active, DEVICE_PULSE, timing + 0x4);
    MEM_W(0, slot) = (int32_t)device;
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
    const DeviceTransfer transfer = {ctx->r4, ctx->r5, (uint32_t)ctx->r6, ctx->r7, MEM_W(0x10, ctx->r29)};
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x30, 0x28));
    ctx->r2 = transfer_from_device(rdram, ctx, transfer);
    ctx->r29 = caller_stack;
}

static gpr select_device_word(uint8_t* rdram, gpr device, uint32_t offset) {
    wait_for_cartridge(rdram);
    if (!aero_japan) select_device(rdram, device);
    return (gpr)(int32_t)(MEM_W(DEVICE_BASE, device) | offset | 0xA0000000u);
}

static void write_device_word(uint8_t* rdram, gpr device, uint32_t offset, int32_t value) {
    const gpr address = select_device_word(rdram, device, offset);
    MEM_W(0, address) = value;
}

static void read_device_word(uint8_t* rdram, gpr device, uint32_t offset, gpr target) {
    const gpr address = select_device_word(rdram, device, offset);
    const int32_t value = MEM_W(0, address);
    MEM_W(0, target) = value;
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
    const int32_t value = MEM_W(0, (gpr)(int32_t)(MEM_W(0, CARTRIDGE_BASE) | offset | 0xA0000000u));
    MEM_W(0, target) = value;
}

void aero_read_cartridge_word(uint8_t* rdram, recomp_context* ctx) {
    read_cartridge_word(rdram, (uint32_t)ctx->r4, ctx->r5);
    ctx->r2 = 0;
}

static void register_device(uint8_t* rdram, recomp_context* ctx, gpr device) {
    if (!aero_japan) MEM_W(DEVICE_SPEED, device) = 0;
    aero_guest_call(rdram, ctx, CLEAR_MEMORY, ADD32(device, DEVICE_TRANSFER),
                    aero_japan ? EARLY_TRANSFER_STATE_SIZE : TRANSFER_STATE_SIZE, ctx->r6, ctx->r7);
    LOOKUP_FUNC(DISABLE_INTERRUPTS)(rdram, ctx);
    ctx->r4 = ctx->r2;
    MEM_W(DEVICE_NEXT, device) = MEM_W(0, DEVICE_LIST);
    MEM_W(0, DEVICE_LIST) = (int32_t)device;
    if (device == DISK_DEVICE) MEM_W(0, CURRENT_DISK) = (int32_t)device;
    LOOKUP_FUNC(RESTORE_INTERRUPTS)(rdram, ctx);
    ctx->r2 = device;
}

void aero_open_cartridge_device(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20, HEADER = 0x1C };
    const int32_t base = (int32_t)0xB0000000u;
    const gpr device = CARTRIDGE_DEVICE;
    if (MEM_W(DEVICE_BASE, device) == base) {
        ctx->r2 = device;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr header = ADD32(ctx->r29, HEADER);
    MEM_B(DEVICE_TYPE, device) = TYPE_CARTRIDGE;
    MEM_W(DEVICE_BASE, device) = base;
    read_cartridge_word(rdram, 0, header);
    const uint32_t timing = MEM_W(0, header);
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
    MEM_B(DEVICE_TYPE, device) = TYPE_DISK;
    MEM_W(DEVICE_BASE, device) = (int32_t)0xA5000000u;
    MEM_B(DEVICE_LATENCY, device) = LATENCY;
    MEM_B(DEVICE_PULSE, device) = PULSE;
    MEM_B(DEVICE_PAGE_SIZE, device) = PAGE_SIZE;
    MEM_B(DEVICE_RELEASE, device) = RELEASE;
    if (!aero_japan) MEM_B(DEVICE_DOMAIN, device) = 1;
    MEM_W(0x24, PI_REGISTERS) = LATENCY;
    MEM_W(0x28, PI_REGISTERS) = PULSE;
    MEM_W(0x2C, PI_REGISTERS) = PAGE_SIZE;
    MEM_W(0x30, PI_REGISTERS) = RELEASE;
    register_device(rdram, ctx, device);
    ctx->r29 = caller_stack;
}

static void post_cartridge_event(uint8_t* rdram, recomp_context* ctx) {
    enum { QUEUE_WAITING = 0x00, QUEUE_COUNT = 0x08, QUEUE_FIRST = 0x0C, QUEUE_SIZE = 0x10, QUEUE_MESSAGES = 0x14 };
    const gpr queue = MEM_W(0, CARTRIDGE_EVENT);
    if (queue == 0) return;
    const int32_t count = MEM_W(QUEUE_COUNT, queue);
    const int32_t size = MEM_W(QUEUE_SIZE, queue);
    if (count >= size) return;
    const uint32_t first = MEM_W(QUEUE_FIRST, queue);
    if (size == 0) do_break(0x80079CACu);
    const int32_t last = (int32_t)(first + (uint32_t)count);
    if (size == -1 && last == INT32_MIN) do_break(0x80079CC4u);
    const int32_t slot = size == -1 ? 0 : last % size;
    MEM_W(0, ADD32(MEM_W(QUEUE_MESSAGES, queue), slot * 4)) = MEM_W(4, CARTRIDGE_EVENT);
    MEM_W(QUEUE_COUNT, queue) = MEM_W(QUEUE_COUNT, queue) + 1;
    if (MEM_W(0, MEM_W(QUEUE_WAITING, queue)) == 0) return;
    ctx->r4 = queue;
    LOOKUP_FUNC(POP_THREAD)(rdram, ctx);
    aero_guest_call(rdram, ctx, ENQUEUE_THREAD, RUN_QUEUE, ctx->r2, ctx->r6, ctx->r7);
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
    const gpr transfer = ADD32(MEM_W(0, CURRENT_DISK), DEVICE_TRANSFER);
    wait_for_cartridge(rdram);
    store_word(rdram, DISK_BUFFER_CONTROL, MEM_W(TRANSFER_CONTROL, transfer) | CONTROL_RESET);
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
    enum { SECTOR_BUFFER = 0x05000400 };
    transfer_from_device(rdram, ctx, (DeviceTransfer){MEM_W(0, CURRENT_DISK), direction, SECTOR_BUFFER,
                                                      MEM_W(BLOCK_BUFFER, block), MEM_W(BLOCK_SECTOR_SIZE, block)});
}

static void advance_block_buffer(uint8_t* rdram, gpr block) {
    MEM_W(BLOCK_BUFFER, block) = (int32_t)ADD32(MEM_W(BLOCK_BUFFER, block), MEM_W(BLOCK_SECTOR_SIZE, block));
}

static void write_next_sector(uint8_t* rdram, recomp_context* ctx, gpr transfer, gpr block, int32_t status) {
    if (status & STATUS_DATA_REQUEST) {
        advance_block_buffer(rdram, block);
        MEM_W(TRANSFER_SECTOR, transfer) = MEM_W(TRANSFER_SECTOR, transfer) + 1;
        transfer_sector(rdram, ctx, block, DEVICE_WRITE);
        return;
    }
    if ((int32_t)ADD32(MEM_W(TRANSFER_SECTOR, transfer), 1) != MEM_HU(TRANSFER_MODE, transfer) * BLOCK_SECTORS) {
        fail_block(rdram, ctx, block, ERROR_SECTOR_COUNT);
        return;
    }
    finish_disk_transfer(rdram);
    MEM_W(BLOCK_ERROR, block) = ERROR_NONE;
    aero_post_cartridge_event(rdram, ctx);
}

static int note_bad_sector(uint8_t* rdram, gpr transfer, gpr block) {
    const int32_t control = MEM_W(0, DISK_BUFFER_CONTROL);
    const int unreadable = (control & CONTROL_BAD_SECTOR) && (control & CONTROL_SECTOR_CHECKED);
    if (!unreadable && !(control & CONTROL_MICRO_ERROR)) return 1;
    const uint32_t bad = MEM_W(BLOCK_BAD_SECTORS, block);
    if (bad < MAX_BAD_SECTORS) {
        MEM_W(BLOCK_BAD_LIST, ADD32(block, bad * 4)) = MEM_W(TRANSFER_SECTOR, transfer) + 1;
    } else if (MEM_HU(TRANSFER_MODE, transfer) != MODE_SECTORS || MEM_W(TRANSFER_SECTOR, transfer) >= BLOCK_SECTORS - 2) {
        return 0;
    }
    MEM_W(BLOCK_BAD_SECTORS, block) = MEM_W(BLOCK_BAD_SECTORS, block) + 1;
    return 1;
}

static void read_correction_data(uint8_t* rdram, recomp_context* ctx, gpr transfer, gpr block) {
    enum { CORRECTION_BUFFER = 0x05000000, CORRECTION_SECTORS = 4 };
    if (MEM_W(TRANSFER_SECTOR, transfer) != LAST_READ_SECTOR) fail_block(rdram, ctx, block, ERROR_SECTOR_COUNT);
    if (MEM_HU(TRANSFER_MODE, transfer) == MODE_TWO_BLOCKS && MEM_HU(TRANSFER_BLOCK, transfer) == 0) {
        const gpr second = ADD32(transfer, TRANSFER_BLOCKS + BLOCK_SIZE);
        MEM_H(TRANSFER_BLOCK, transfer) = 1;
        MEM_W(TRANSFER_SECTOR, transfer) = -1;
        MEM_W(BLOCK_BUFFER, second) = (int32_t)SUB32(MEM_W(BLOCK_BUFFER, second), MEM_W(BLOCK_SECTOR_SIZE, second));
        MEM_W(BLOCK_ERROR, block) = ERROR_NOT_READY;
    } else {
        finish_disk_transfer(rdram);
        MEM_W(TRANSFER_COMMAND, transfer) = COMMAND_FINISHED;
        MEM_W(BLOCK_ERROR, block) = ERROR_NONE;
    }
    const int32_t size = (int32_t)((uint32_t)MEM_W(BLOCK_SECTOR_SIZE, block) * CORRECTION_SECTORS);
    transfer_from_device(rdram, ctx, (DeviceTransfer){MEM_W(0, CURRENT_DISK), DEVICE_READ, CORRECTION_BUFFER,
                                                      MEM_W(BLOCK_CORRECTION, block), size});
}

static int finish_first_block(uint8_t* rdram, recomp_context* ctx, gpr transfer) {
    const gpr first = ADD32(transfer, TRANSFER_BLOCKS);
    if (MEM_W(BLOCK_BAD_SECTORS, first) == 0) {
        const gpr correction = MEM_W(BLOCK_CORRECTION, first);
        if ((MEM_W(0, correction) | MEM_W(4, correction) | MEM_W(8, correction) | MEM_W(12, correction)) != 0) {
            fail_block(rdram, ctx, first, ERROR_SECTOR_COUNT);
            return 0;
        }
    }
    MEM_W(BLOCK_ERROR, first) = ERROR_NONE;
    aero_post_cartridge_event(rdram, ctx);
    return 1;
}

static void read_next_sector(uint8_t* rdram, recomp_context* ctx, gpr transfer, gpr block, int32_t status) {
    enum { CORRECTION_LAG = 17 };
    if (MEM_HU(TRANSFER_MODE, transfer) == MODE_SECTORS) {
        if ((int32_t)ADD32(MEM_W(BLOCK_BAD_SECTORS, block), CORRECTION_LAG) < MEM_W(TRANSFER_SECTOR, transfer)) {
            fail_block(rdram, ctx, block, ERROR_NONE);
            return;
        }
        if (!(status & STATUS_DATA_REQUEST)) {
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
    if (status & STATUS_CORRECTION) {
        read_correction_data(rdram, ctx, transfer, block);
        return;
    }
    const int second_started = MEM_W(TRANSFER_SECTOR, transfer) == -1 &&
                               MEM_HU(TRANSFER_MODE, transfer) == MODE_TWO_BLOCKS &&
                               MEM_HU(TRANSFER_BLOCK, transfer) == 1;
    if (second_started && !finish_first_block(rdram, ctx, transfer)) return;
    MEM_W(TRANSFER_SECTOR, transfer) = MEM_W(TRANSFER_SECTOR, transfer) + 1;
    const int past_end = MEM_W(TRANSFER_SECTOR, transfer) >= BLOCK_SECTORS;
    if (past_end != !(status & STATUS_DATA_REQUEST)) {
        fail_block(rdram, ctx, block, ERROR_SECTOR_COUNT);
        return;
    }
    if (past_end) return;
    transfer_sector(rdram, ctx, block, DEVICE_READ);
    MEM_W(BLOCK_ERROR, block) = ERROR_NONE;
}

static int32_t read_disk_status(uint8_t* rdram) {
    wait_for_cartridge(rdram);
    return MEM_W(0, DISK_STATUS);
}

static int handle_disk_interrupt(uint8_t* rdram, recomp_context* ctx) {
    const gpr transfer = ADD32(MEM_W(0, CURRENT_DISK), DEVICE_TRANSFER);
    const gpr block = ADD32(transfer, TRANSFER_BLOCKS + MEM_HU(TRANSFER_BLOCK, transfer) * BLOCK_SIZE);
    if (MEM_W(PI_STATUS, PI_REGISTERS) & PI_DMA_BUSY) {
        MEM_W(0, INTERRUPT_MASK) = MEM_W(0, INTERRUPT_MASK) & ~CARTRIDGE_INTERRUPT;
        MEM_W(BLOCK_ERROR, block) = ERROR_DMA_ACTIVE;
        aero_post_cartridge_event(rdram, ctx);
        return 1;
    }
    const int32_t status = read_disk_status(rdram);
    if (status & STATUS_MECHANISM) {
        wait_for_cartridge(rdram);
        store_word(rdram, DISK_BUFFER_CONTROL, MEM_W(TRANSFER_CONTROL, transfer) | CONTROL_ACKNOWLEDGE);
        MEM_W(BLOCK_ERROR, block) = ERROR_NONE;
        return 0;
    }
    const int32_t command = MEM_W(TRANSFER_COMMAND, transfer);
    if (command == COMMAND_FINISHED) return 1;
    if (status & STATUS_BUFFER_ERROR) {
        read_disk_status(rdram);
        MEM_W(BLOCK_ERROR, block) = ERROR_NOT_READY;
        aero_post_cartridge_event(rdram, ctx);
        finish_disk_transfer(rdram);
    } else if (command == COMMAND_WRITE) {
        write_next_sector(rdram, ctx, transfer, block, status);
    } else if (command == COMMAND_READ) {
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

    MANAGER_REQUESTS = 0x08,
    MANAGER_DONE = 0x0C,
    MANAGER_ACCESS = 0x10,
    MANAGER_CARTRIDGE_DMA = 0x14,
    MANAGER_DEVICE_DMA = 0x18,

    REQUEST_KIND = 0x00,
    REQUEST_REPLY = 0x04,
    REQUEST_BUFFER = 0x08,
    REQUEST_OFFSET = 0x0C,
    REQUEST_SIZE = 0x10,
    REQUEST_DEVICE = 0x14,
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
    return aero_japan ? (DiskLayout){0x14, 0x1C, 0x20, 0x00, 0x08, 0x10}
                      : (DiskLayout){TRANSFER_CONTROL, TRANSFER_BLOCKS, BLOCK_SIZE, BLOCK_BUFFER, BLOCK_SECTOR_SIZE,
                                     TRANSFER_BLOCKS + BLOCK_ERROR};
}

static void wait_for_message(uint8_t* rdram, recomp_context* ctx, gpr queue, int32_t slot) {
    aero_guest_call(rdram, ctx, SDK_OS_RECV_MESG, queue, ADD32(ctx->r29, slot), OS_MESG_BLOCK, ctx->r7);
}

static void send_reply(uint8_t* rdram, recomp_context* ctx, gpr request) {
    aero_guest_call(rdram, ctx, SDK_OS_SEND_MESG, MEM_W(REQUEST_REPLY, request), request, OS_MESG_NOBLOCK, ctx->r7);
}

static void release_access(uint8_t* rdram, recomp_context* ctx, gpr manager) {
    aero_guest_call(rdram, ctx, SDK_OS_SEND_MESG, MEM_W(MANAGER_ACCESS, manager), 0, OS_MESG_NOBLOCK, ctx->r7);
}

static gpr current_request(uint8_t* rdram, recomp_context* ctx) { return MEM_W(FRAME_REQUEST, ctx->r29); }

static gpr request_device(uint8_t* rdram, recomp_context* ctx) {
    return MEM_W(REQUEST_DEVICE, current_request(rdram, ctx));
}

static void recover_disk(uint8_t* rdram, recomp_context* ctx) {
    enum { STATUS_OFFSET = 0x05000508, CONTROL_OFFSET = 0x05000510, RECOVERED_SOURCES = 0x100C01 };
    const gpr transfer = ADD32(request_device(rdram, ctx), DEVICE_TRANSFER);
    const gpr block = ADD32(transfer, TRANSFER_BLOCKS + MEM_HU(TRANSFER_BLOCK, transfer) * BLOCK_SIZE);
    if (MEM_W(BLOCK_ERROR, block) != ERROR_DMA_ACTIVE) return;
    const gpr status = ADD32(ctx->r29, FRAME_STATUS);
    write_device_word(rdram, request_device(rdram, ctx), CONTROL_OFFSET,
                      MEM_W(TRANSFER_CONTROL, transfer) | CONTROL_RESET);
    write_device_word(rdram, request_device(rdram, ctx), CONTROL_OFFSET, MEM_W(TRANSFER_CONTROL, transfer));
    read_device_word(rdram, request_device(rdram, ctx), STATUS_OFFSET, status);
    if (MEM_W(0, status) & STATUS_MECHANISM) {
        write_device_word(rdram, request_device(rdram, ctx), CONTROL_OFFSET,
                          MEM_W(TRANSFER_CONTROL, transfer) | CONTROL_ACKNOWLEDGE);
    }
    MEM_W(BLOCK_ERROR, block) = ERROR_RESET;
    MEM_W(PI_STATUS, PI_REGISTERS) = PI_CLEAR_INTERRUPT;
    ctx->r4 = RECOVERED_SOURCES;
    LOOKUP_FUNC(ENABLE_SOURCES)(rdram, ctx);
}

static void run_disk_request(uint8_t* rdram, recomp_context* ctx, gpr manager) {
    enum { CONTROL_OFFSET = 0x05000510 };
    const DiskLayout layout = disk_layout();
    const gpr transfer = ADD32(request_device(rdram, ctx), DEVICE_TRANSFER);
    const gpr block = ADD32(transfer, layout.blocks + MEM_HU(TRANSFER_BLOCK, transfer) * layout.block_size);
    MEM_W(TRANSFER_SECTOR, transfer) = -1;
    if (MEM_HU(TRANSFER_MODE, transfer) != MODE_SECTORS) {
        MEM_W(layout.buffer, block) = (int32_t)SUB32(MEM_W(layout.buffer, block), MEM_W(layout.sector_size, block));
    }
    int two_replies = MEM_HU(TRANSFER_MODE, transfer) == MODE_TWO_BLOCKS &&
                      MEM_W(DEVICE_TRANSFER + TRANSFER_COMMAND, request_device(rdram, ctx)) == COMMAND_READ;
    wait_for_message(rdram, ctx, MEM_W(MANAGER_ACCESS, manager), FRAME_ACCESS);
    ctx->r4 = TRANSFER_INTERRUPT;
    LOOKUP_FUNC(DISABLE_SOURCES)(rdram, ctx);
    write_device_word(rdram, request_device(rdram, ctx), CONTROL_OFFSET,
                      MEM_W(layout.control, transfer) | INT32_MIN);
    for (;;) {
        wait_for_message(rdram, ctx, MEM_W(MANAGER_DONE, manager), FRAME_DONE);
        if (!aero_japan) recover_disk(rdram, ctx);
        send_reply(rdram, ctx, current_request(rdram, ctx));
        if (!two_replies || MEM_W(DEVICE_TRANSFER + layout.double_pending, request_device(rdram, ctx)) != 0) break;
        two_replies = 0;
    }
    release_access(rdram, ctx, manager);
    if (MEM_HU(DEVICE_TRANSFER + TRANSFER_BLOCK, request_device(rdram, ctx)) == 1) LOOKUP_FUNC(YIELD_THREAD)(rdram, ctx);
}

static gpr start_cartridge_request(uint8_t* rdram, recomp_context* ctx, gpr manager, gpr direction) {
    wait_for_message(rdram, ctx, MEM_W(MANAGER_ACCESS, manager), FRAME_ACCESS);
    const gpr request = current_request(rdram, ctx);
    const gpr start = MEM_W(MANAGER_CARTRIDGE_DMA, manager);
    return aero_guest_result(rdram, ctx, (uint32_t)start, direction, MEM_W(REQUEST_OFFSET, request),
                             MEM_W(REQUEST_BUFFER, request), MEM_W(REQUEST_SIZE, request));
}

static gpr start_device_request(uint8_t* rdram, recomp_context* ctx, gpr manager, gpr direction) {
    wait_for_message(rdram, ctx, MEM_W(MANAGER_ACCESS, manager), FRAME_ACCESS);
    const gpr request = current_request(rdram, ctx);
    MEM_W(0x10, ctx->r29) = MEM_W(REQUEST_SIZE, request);
    const gpr start = MEM_W(MANAGER_DEVICE_DMA, manager);
    return aero_guest_result(rdram, ctx, (uint32_t)start, MEM_W(REQUEST_DEVICE, request), direction,
                             MEM_W(REQUEST_OFFSET, request), MEM_W(REQUEST_BUFFER, request));
}

static gpr start_request(uint8_t* rdram, recomp_context* ctx, gpr manager) {
    enum {
        KIND_ECHO = 10,
        KIND_CARTRIDGE_READ = 11,
        KIND_CARTRIDGE_WRITE = 12,
        KIND_DEVICE_READ = 15,
        KIND_DEVICE_WRITE = 16,
    };
    const gpr request = current_request(rdram, ctx);
    switch (MEM_HU(REQUEST_KIND, request)) {
        case KIND_CARTRIDGE_READ: return start_cartridge_request(rdram, ctx, manager, DEVICE_READ);
        case KIND_CARTRIDGE_WRITE: return start_cartridge_request(rdram, ctx, manager, DEVICE_WRITE);
        case KIND_DEVICE_READ: return start_device_request(rdram, ctx, manager, DEVICE_READ);
        case KIND_DEVICE_WRITE: return start_device_request(rdram, ctx, manager, DEVICE_WRITE);
        case KIND_ECHO: send_reply(rdram, ctx, request); return DEVICE_FAILED;
        default: return DEVICE_FAILED;
    }
}

static int is_disk_request(uint8_t* rdram, gpr request) {
    const gpr device = MEM_W(REQUEST_DEVICE, request);
    if (device == 0 || MEM_BU(DEVICE_TYPE, device) != TYPE_DISK) return 0;
    return (uint32_t)MEM_W(DEVICE_TRANSFER + TRANSFER_COMMAND, device) <= COMMAND_WRITE;
}

void aero_run_cartridge_manager(uint8_t* rdram, recomp_context* ctx) {
    const gpr manager = ctx->r4;
    aero_guest_enter(ctx, MANAGER_FRAME);
    MEM_W(FRAME_REQUEST, ctx->r29) = 0;
    for (;;) {
        wait_for_message(rdram, ctx, MEM_W(MANAGER_REQUESTS, manager), FRAME_REQUEST);
        if (is_disk_request(rdram, current_request(rdram, ctx))) {
            run_disk_request(rdram, ctx, manager);
            continue;
        }
        if (start_request(rdram, ctx, manager) != 0) continue;
        wait_for_message(rdram, ctx, MEM_W(MANAGER_DONE, manager), FRAME_DONE);
        send_reply(rdram, ctx, current_request(rdram, ctx));
        release_access(rdram, ctx, manager);
    }
}

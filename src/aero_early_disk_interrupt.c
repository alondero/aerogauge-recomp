#include "aero_guest_sdk.h"

#define DISABLE_INTERRUPTS  0x80070A40u
#define RESTORE_INTERRUPTS  0x80070A60u
#define POP_THREAD          0x800711E4u
#define ENQUEUE_THREAD      0x8007119Cu
#define START_DEVICE_DMA    0x800791C0u
#define RESET_TRANSFER      0x800779F0u
#define POST_EVENT          0x80077AD8u

#define FIXED(address)      ((gpr)(int32_t)(address))
#define INTERRUPT_HANDLERS  FIXED(0x80092360u)
#define INTERRUPT_MASK      FIXED(0x800915CCu)
#define DISK_ENABLED        FIXED(0x800915D0u)
#define RUN_QUEUE           FIXED(0x80092348u)
#define CARTRIDGE_EVENT     FIXED(0x801A7B70u)
#define CURRENT_DISK        FIXED(0x801AB3B0u)
#define PI_STATUS           FIXED(0xA4600010u)
#define DISK_STATUS         FIXED(0xA5000508u)
#define DISK_BUFFER_CONTROL FIXED(0xA5000510u)

enum {
    DEVICE_READ = 0,
    DEVICE_WRITE = 1,

    PI_DMA_BUSY = 0x1,
    PI_IO_BUSY = 0x2,
    PI_CLEAR_INTERRUPT = 0x2,
    PI_RESET_AND_CLEAR = 0x3,

    DEVICE_TRANSFER = 0x14,
    TRANSFER_COMMAND = 0x00,
    TRANSFER_MODE = 0x04,
    TRANSFER_BLOCK = 0x06,
    TRANSFER_SECTOR = 0x08,
    TRANSFER_ERROR = 0x10,
    TRANSFER_CONTROL = 0x14,
    TRANSFER_BLOCKS = 0x1C,

    BLOCK_BUFFER = 0x00,
    BLOCK_CORRECTION = 0x04,
    BLOCK_SECTOR_SIZE = 0x08,
    BLOCK_BAD_SECTORS = 0x0C,
    BLOCK_BAD_LIST = 0x10,
    BLOCK_SIZE = 0x20,

    COMMAND_READ = 0,
    COMMAND_WRITE = 1,
    MODE_TWO_BLOCKS = 2,
    MODE_SECTORS = 3,

    ERROR_NONE = 0,
    ERROR_BUFFER = 3,
    ERROR_SECTOR_COUNT = 6,
    ERROR_UNREADABLE = 0x11,
    ERROR_RESET = 0x4B,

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

    TRANSFER_INTERRUPT = 0x100401,
};

static gpr current_transfer(uint8_t* rdram) { return ADD32(MEM_W(0, CURRENT_DISK), DEVICE_TRANSFER); }

static void wait_for_device(uint8_t* rdram) {
    while (MEM_W(0, PI_STATUS) & PI_IO_BUSY) {}
}

static void write_control(uint8_t* rdram, gpr transfer, int32_t command) {
    wait_for_device(rdram);
    const int32_t control = MEM_W(TRANSFER_CONTROL, transfer) | command;
    MEM_W(0, DISK_BUFFER_CONTROL) = control;
}

static void acknowledge_transfer(uint8_t* rdram) {
    MEM_W(0, PI_STATUS) = PI_CLEAR_INTERRUPT;
    MEM_W(0, INTERRUPT_MASK) = MEM_W(0, INTERRUPT_MASK) | TRANSFER_INTERRUPT;
}

static void post_event(uint8_t* rdram, recomp_context* ctx) { LOOKUP_FUNC(POST_EVENT)(rdram, ctx); }

void aero_set_interrupt_handler(uint8_t* rdram, recomp_context* ctx) {
    const gpr slot = ADD32(INTERRUPT_HANDLERS, S32((uint32_t)ctx->r4 << 2));
    const int32_t handler = (int32_t)ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    LOOKUP_FUNC(DISABLE_INTERRUPTS)(rdram, ctx);
    ctx->r4 = ctx->r2;
    MEM_W(0, slot) = handler;
    LOOKUP_FUNC(RESTORE_INTERRUPTS)(rdram, ctx);
    ctx->r29 = caller_stack;
}

static void queue_event(uint8_t* rdram, recomp_context* ctx) {
    enum { QUEUE_WAITING = 0x00, QUEUE_COUNT = 0x08, QUEUE_FIRST = 0x0C, QUEUE_SIZE = 0x10, QUEUE_MESSAGES = 0x14 };
    const gpr queue = MEM_W(0, CARTRIDGE_EVENT);
    if (queue == 0) return;
    const int32_t count = MEM_W(QUEUE_COUNT, queue);
    const int32_t size = MEM_W(QUEUE_SIZE, queue);
    if (count >= size) return;
    const uint32_t first = MEM_W(QUEUE_FIRST, queue);
    if (size == 0) do_break(0x80077B58u);
    const int32_t last = (int32_t)(first + (uint32_t)count);
    if (size == -1 && last == INT32_MIN) do_break(0x80077B70u);
    const int32_t slot = size == -1 ? 0 : last % size;
    MEM_W(0, ADD32(MEM_W(QUEUE_MESSAGES, queue), slot * 4)) = MEM_W(4, CARTRIDGE_EVENT);
    MEM_W(QUEUE_COUNT, queue) = MEM_W(QUEUE_COUNT, queue) + 1;
    if (MEM_W(0, MEM_W(QUEUE_WAITING, queue)) == 0) return;
    ctx->r4 = queue;
    LOOKUP_FUNC(POP_THREAD)(rdram, ctx);
    aero_guest_call(rdram, ctx, ENQUEUE_THREAD, RUN_QUEUE, ctx->r2, ctx->r6, ctx->r7);
}

void aero_post_early_cartridge_event(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    queue_event(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_reset_early_disk_transfer(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const gpr transfer = current_transfer(rdram);
    write_control(rdram, transfer, CONTROL_RESET);
    write_control(rdram, transfer, 0);
    post_event(rdram, ctx);
    acknowledge_transfer(rdram);
    ctx->r29 = caller_stack;
}

static void fail_transfer(uint8_t* rdram, recomp_context* ctx, gpr transfer, int32_t error) {
    MEM_W(TRANSFER_ERROR, transfer) = error;
    LOOKUP_FUNC(RESET_TRANSFER)(rdram, ctx);
}

typedef struct {
    gpr direction;
    gpr disk_buffer;
    gpr memory;
    int32_t size;
} SectorDma;

static void start_dma(uint8_t* rdram, recomp_context* ctx, SectorDma dma) {
    MEM_W(0x10, ctx->r29) = dma.size;
    aero_guest_call(rdram, ctx, START_DEVICE_DMA, MEM_W(0, CURRENT_DISK), dma.direction, dma.disk_buffer, dma.memory);
}

static void transfer_sector(uint8_t* rdram, recomp_context* ctx, gpr block, gpr direction) {
    enum { SECTOR_BUFFER = 0x05000400 };
    start_dma(rdram, ctx, (SectorDma){direction, SECTOR_BUFFER, MEM_W(BLOCK_BUFFER, block),
                                      MEM_W(BLOCK_SECTOR_SIZE, block)});
}

static void advance_buffer(uint8_t* rdram, gpr block) {
    MEM_W(BLOCK_BUFFER, block) = (int32_t)ADD32(MEM_W(BLOCK_BUFFER, block), MEM_W(BLOCK_SECTOR_SIZE, block));
}

static void write_sector(uint8_t* rdram, recomp_context* ctx, gpr transfer, gpr block, int32_t status) {
    const gpr next_sector = ADD32(MEM_W(TRANSFER_SECTOR, transfer), 1);
    if (status & STATUS_DATA_REQUEST) {
        advance_buffer(rdram, block);
        MEM_W(TRANSFER_SECTOR, transfer) = (int32_t)next_sector;
        transfer_sector(rdram, ctx, block, DEVICE_WRITE);
        return;
    }
    if ((int32_t)next_sector != MEM_HU(TRANSFER_MODE, transfer) * BLOCK_SECTORS) {
        fail_transfer(rdram, ctx, transfer, ERROR_SECTOR_COUNT);
        return;
    }
    acknowledge_transfer(rdram);
    MEM_W(TRANSFER_ERROR, transfer) = ERROR_NONE;
    post_event(rdram, ctx);
}

static int accept_sector(uint8_t* rdram, gpr transfer, gpr block) {
    const int32_t control = MEM_W(0, DISK_BUFFER_CONTROL);
    const int unreadable = (control & CONTROL_BAD_SECTOR) && (control & CONTROL_SECTOR_CHECKED);
    if (!unreadable && !(control & CONTROL_MICRO_ERROR)) return 1;
    const uint32_t bad = MEM_W(BLOCK_BAD_SECTORS, block);
    const gpr sector = MEM_W(TRANSFER_SECTOR, transfer);
    if (bad < MAX_BAD_SECTORS) {
        MEM_W(BLOCK_BAD_LIST, ADD32(block, bad * 4)) = (int32_t)ADD32(sector, 1);
    } else if (MEM_HU(TRANSFER_MODE, transfer) != MODE_SECTORS || (int32_t)sector >= BLOCK_SECTORS - 2) {
        return 0;
    }
    MEM_W(BLOCK_BAD_SECTORS, block) = MEM_W(BLOCK_BAD_SECTORS, block) + 1;
    return 1;
}

static int is_two_block_transfer(uint8_t* rdram, gpr transfer, int block) {
    return MEM_HU(TRANSFER_MODE, transfer) == MODE_TWO_BLOCKS && MEM_HU(TRANSFER_BLOCK, transfer) == block;
}

static void read_correction(uint8_t* rdram, recomp_context* ctx, gpr transfer, gpr block) {
    enum { CORRECTION_BUFFER = 0x05000000, CORRECTION_SECTORS = 4 };
    if (MEM_W(TRANSFER_SECTOR, transfer) != LAST_READ_SECTOR) fail_transfer(rdram, ctx, transfer, ERROR_SECTOR_COUNT);
    if (is_two_block_transfer(rdram, transfer, 0)) {
        const gpr second = ADD32(transfer, TRANSFER_BLOCKS + BLOCK_SIZE);
        MEM_H(TRANSFER_BLOCK, transfer) = 1;
        MEM_W(TRANSFER_SECTOR, transfer) = -1;
        MEM_W(BLOCK_BUFFER, second) = (int32_t)SUB32(MEM_W(BLOCK_BUFFER, second), MEM_W(BLOCK_SECTOR_SIZE, second));
    } else {
        acknowledge_transfer(rdram);
    }
    const int32_t size = (int32_t)((uint32_t)MEM_W(BLOCK_SECTOR_SIZE, block) * CORRECTION_SECTORS);
    start_dma(rdram, ctx, (SectorDma){DEVICE_READ, CORRECTION_BUFFER, MEM_W(BLOCK_CORRECTION, block), size});
    MEM_W(TRANSFER_ERROR, transfer) = ERROR_NONE;
}

static int finish_first_block(uint8_t* rdram, recomp_context* ctx, gpr transfer) {
    const gpr first = ADD32(transfer, TRANSFER_BLOCKS);
    if (MEM_W(BLOCK_BAD_SECTORS, first) == 0) {
        const gpr correction = MEM_W(BLOCK_CORRECTION, first);
        if ((MEM_W(0, correction) | MEM_W(4, correction) | MEM_W(8, correction) | MEM_W(12, correction)) != 0) {
            fail_transfer(rdram, ctx, transfer, ERROR_SECTOR_COUNT);
            return 0;
        }
    }
    MEM_W(TRANSFER_ERROR, transfer) = ERROR_NONE;
    post_event(rdram, ctx);
    return 1;
}

static int check_sector_mode(uint8_t* rdram, recomp_context* ctx, gpr transfer, gpr block, int32_t status) {
    enum { CORRECTION_LAG = 17 };
    if ((int32_t)ADD32(MEM_W(BLOCK_BAD_SECTORS, block), CORRECTION_LAG) < MEM_W(TRANSFER_SECTOR, transfer)) {
        fail_transfer(rdram, ctx, transfer, ERROR_NONE);
        return 0;
    }
    if (!(status & STATUS_DATA_REQUEST)) {
        fail_transfer(rdram, ctx, transfer, ERROR_UNREADABLE);
        return 0;
    }
    return 1;
}

static void read_sector(uint8_t* rdram, recomp_context* ctx, gpr transfer, gpr block, int32_t status) {
    if (MEM_HU(TRANSFER_MODE, transfer) == MODE_SECTORS) {
        if (!check_sector_mode(rdram, ctx, transfer, block, status)) return;
    } else {
        advance_buffer(rdram, block);
    }
    if (!accept_sector(rdram, transfer, block)) {
        fail_transfer(rdram, ctx, transfer, ERROR_UNREADABLE);
        return;
    }
    if (status & STATUS_CORRECTION) {
        read_correction(rdram, ctx, transfer, block);
        return;
    }
    const int second_started = MEM_W(TRANSFER_SECTOR, transfer) == -1 && is_two_block_transfer(rdram, transfer, 1);
    if (second_started && !finish_first_block(rdram, ctx, transfer)) return;
    MEM_W(TRANSFER_SECTOR, transfer) = MEM_W(TRANSFER_SECTOR, transfer) + 1;
    const int past_end = MEM_W(TRANSFER_SECTOR, transfer) >= BLOCK_SECTORS;
    if (past_end != !(status & STATUS_DATA_REQUEST)) {
        fail_transfer(rdram, ctx, transfer, ERROR_SECTOR_COUNT);
        return;
    }
    if (past_end) return;
    transfer_sector(rdram, ctx, block, DEVICE_READ);
    MEM_W(TRANSFER_ERROR, transfer) = ERROR_NONE;
}

static void abandon_dma(uint8_t* rdram, recomp_context* ctx, gpr transfer) {
    MEM_W(0, PI_STATUS) = PI_RESET_AND_CLEAR;
    wait_for_device(rdram);
    if (MEM_W(0, DISK_STATUS) & STATUS_MECHANISM) write_control(rdram, transfer, CONTROL_ACKNOWLEDGE);
    fail_transfer(rdram, ctx, transfer, ERROR_RESET);
}

static int handle_interrupt(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_W(0, DISK_ENABLED) == 0) return 0;
    const gpr transfer = current_transfer(rdram);
    const gpr block = ADD32(transfer, TRANSFER_BLOCKS + MEM_HU(TRANSFER_BLOCK, transfer) * BLOCK_SIZE);
    if (MEM_W(0, PI_STATUS) & PI_DMA_BUSY) {
        abandon_dma(rdram, ctx, transfer);
        return 1;
    }
    wait_for_device(rdram);
    const int32_t status = MEM_W(0, DISK_STATUS);
    if (status & STATUS_MECHANISM) {
        write_control(rdram, transfer, CONTROL_ACKNOWLEDGE);
        MEM_W(TRANSFER_ERROR, transfer) = ERROR_NONE;
        return 0;
    }
    const int32_t command = MEM_W(TRANSFER_COMMAND, transfer);
    if (status & STATUS_BUFFER_ERROR) {
        fail_transfer(rdram, ctx, transfer, ERROR_BUFFER);
    } else if (command == COMMAND_WRITE) {
        write_sector(rdram, ctx, transfer, block, status);
    } else if (command == COMMAND_READ) {
        read_sector(rdram, ctx, transfer, block, status);
    } else {
        fail_transfer(rdram, ctx, transfer, ERROR_RESET);
    }
    return 1;
}

void aero_handle_early_disk_interrupt(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    ctx->r2 = handle_interrupt(rdram, ctx);
    ctx->r29 = caller_stack;
}

#include "sdk/sdk_kernel.h"

enum {
    EARLY_ERROR_NONE = 0,
    EARLY_ERROR_BUFFER = 3,
    EARLY_ERROR_SECTOR_COUNT = 6,
    EARLY_ERROR_UNREADABLE = 0x11,
    EARLY_ERROR_RESET = 0x4B,
};

static gpr current_transfer(uint8_t* rdram) { return ADD32(GLOBAL_W(CURRENT_DISK), DEVICE_TRANSFER); }

static void wait_for_device(uint8_t* rdram) {
    while (GLOBAL_W(PI_STATUS_REGISTER) & PI_IO_BUSY) {}
}

static void write_control(uint8_t* rdram, gpr transfer, int32_t command) {
    wait_for_device(rdram);
    const int32_t control = MEM_W(EARLY_TRANSFER_CONTROL, transfer) | command;
    GLOBAL_W(DISK_BUFFER_CONTROL) = control;
}

static void acknowledge_transfer(uint8_t* rdram) {
    GLOBAL_W(PI_STATUS_REGISTER) = PI_CLEAR_INTERRUPT;
    GLOBAL_W(INTERRUPT_MASK) = GLOBAL_W(INTERRUPT_MASK) | INTERRUPT_PI;
}

static void post_event(uint8_t* rdram, recomp_context* ctx) {
    LOOKUP_FUNC(AERO_ENTRY_JP(aero_post_early_cartridge_event))(rdram, ctx);
}

void aero_set_interrupt_handler(uint8_t* rdram, recomp_context* ctx) {
    enum { HANDLER_SIZE = 4 };
    const gpr slot = ADD32(INTERRUPT_HANDLERS, S32((uint32_t)ctx->r4 * HANDLER_SIZE));
    const int32_t handler = (int32_t)ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    LOOKUP_FUNC(AERO_ENTRY_JP(aero_disable_interrupts))(rdram, ctx);
    ctx->r4 = ctx->r2;
    POINTEE_W(slot) = handler;
    LOOKUP_FUNC(AERO_ENTRY_JP(aero_restore_interrupts))(rdram, ctx);
    ctx->r29 = caller_stack;
}

static void queue_event(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = MEM_W(EVENT_QUEUE, EARLY_CARTRIDGE_EVENT);
    if (queue == 0) return;
    const int32_t count = MEM_W(QUEUE_COUNT, queue);
    const int32_t capacity = MEM_W(QUEUE_CAPACITY, queue);
    if (count >= capacity) return;
    const uint32_t first = MEM_W(QUEUE_FIRST, queue);
    if (capacity == 0) do_break((uint32_t)POST_EARLY_EVENT_ZERO_TRAP);
    const int32_t last = (int32_t)(first + (uint32_t)count);
    if (capacity == -1 && last == INT32_MIN) do_break((uint32_t)POST_EARLY_EVENT_OVERFLOW_TRAP);
    const int32_t slot = capacity == -1 ? 0 : last % capacity;
    POINTEE_W(ADD32(MEM_W(QUEUE_MESSAGES, queue), slot * QUEUE_MESSAGE_SIZE)) =
        MEM_W(EVENT_MESSAGE, EARLY_CARTRIDGE_EVENT);
    MEM_W(QUEUE_COUNT, queue) = MEM_W(QUEUE_COUNT, queue) + 1;
    if (MEM_W(THREAD_NEXT, MEM_W(QUEUE_RECEIVERS, queue)) == 0) return;
    ctx->r4 = queue;
    LOOKUP_FUNC(AERO_ENTRY_JP(aero_pop_thread))(rdram, ctx);
    aero_guest_call(rdram, ctx, AERO_ENTRY_JP(aero_enqueue_thread), RUN_QUEUE, ctx->r2, ctx->r6, ctx->r7);
}

void aero_post_early_cartridge_event(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    queue_event(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_reset_early_disk_transfer(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const gpr transfer = current_transfer(rdram);
    write_control(rdram, transfer, DISK_CONTROL_RESET);
    write_control(rdram, transfer, 0);
    post_event(rdram, ctx);
    acknowledge_transfer(rdram);
    ctx->r29 = caller_stack;
}

static void fail_transfer(uint8_t* rdram, recomp_context* ctx, gpr transfer, int32_t error) {
    MEM_W(EARLY_TRANSFER_ERROR, transfer) = error;
    LOOKUP_FUNC(AERO_ENTRY_JP(aero_reset_early_disk_transfer))(rdram, ctx);
}

typedef struct {
    gpr direction;
    gpr disk_buffer;
    gpr memory;
    int32_t size;
} SectorDma;

static void start_dma(uint8_t* rdram, recomp_context* ctx, SectorDma dma) {
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = dma.size;
    aero_guest_call(rdram, ctx, AERO_ENTRY_JP(aero_start_device_dma), GLOBAL_W(CURRENT_DISK), dma.direction,
                    dma.disk_buffer, dma.memory);
}

static void transfer_sector(uint8_t* rdram, recomp_context* ctx, gpr block, gpr direction) {
    start_dma(rdram, ctx, (SectorDma){direction, DISK_SECTOR_BUFFER, MEM_W(EARLY_BLOCK_BUFFER, block),
                                      MEM_W(EARLY_BLOCK_SECTOR_SIZE, block)});
}

static void advance_buffer(uint8_t* rdram, gpr block) {
    MEM_W(EARLY_BLOCK_BUFFER, block) =
        (int32_t)ADD32(MEM_W(EARLY_BLOCK_BUFFER, block), MEM_W(EARLY_BLOCK_SECTOR_SIZE, block));
}

static void write_sector(uint8_t* rdram, recomp_context* ctx, gpr transfer, gpr block, int32_t status) {
    const int32_t next_sector = S32((uint32_t)MEM_W(TRANSFER_SECTOR, transfer) + 1);
    if (status & DISK_STATUS_DATA_REQUEST) {
        advance_buffer(rdram, block);
        MEM_W(TRANSFER_SECTOR, transfer) = next_sector;
        transfer_sector(rdram, ctx, block, DEVICE_WRITE);
        return;
    }
    if (next_sector != MEM_HU(TRANSFER_MODE, transfer) * DISK_BLOCK_SECTORS) {
        fail_transfer(rdram, ctx, transfer, EARLY_ERROR_SECTOR_COUNT);
        return;
    }
    acknowledge_transfer(rdram);
    MEM_W(EARLY_TRANSFER_ERROR, transfer) = EARLY_ERROR_NONE;
    post_event(rdram, ctx);
}

static int accept_sector(uint8_t* rdram, gpr transfer, gpr block) {
    const int32_t control = GLOBAL_W(DISK_BUFFER_CONTROL);
    const int uncorrected = (control & DISK_CONTROL_SINGLE_ERROR) && (control & DISK_CONTROL_DOUBLE_ERROR);
    if (!uncorrected && !(control & DISK_CONTROL_MICRO_ERROR)) return 1;
    const uint32_t bad = MEM_W(EARLY_BLOCK_BAD_SECTORS, block);
    const gpr sector = MEM_W(TRANSFER_SECTOR, transfer);
    if (bad < DISK_BAD_SECTOR_LIMIT) {
        MEM_W(EARLY_BLOCK_BAD_LIST, ADD32(block, bad * BAD_SECTOR_ENTRY_SIZE)) = S32((uint32_t)sector + 1);
    } else if (MEM_HU(TRANSFER_MODE, transfer) != DISK_MODE_SECTORS || (int32_t)sector >= DISK_BLOCK_SECTORS - 2) {
        return 0;
    }
    MEM_W(EARLY_BLOCK_BAD_SECTORS, block) = MEM_W(EARLY_BLOCK_BAD_SECTORS, block) + 1;
    return 1;
}

static int is_two_block_transfer(uint8_t* rdram, gpr transfer, int block) {
    return MEM_HU(TRANSFER_MODE, transfer) == DISK_MODE_TWO_BLOCKS && MEM_HU(TRANSFER_BLOCK, transfer) == block;
}

static void read_correction(uint8_t* rdram, recomp_context* ctx, gpr transfer, gpr block) {
    if (MEM_W(TRANSFER_SECTOR, transfer) != DISK_LAST_READ_SECTOR) {
        fail_transfer(rdram, ctx, transfer, EARLY_ERROR_SECTOR_COUNT);
    }
    if (is_two_block_transfer(rdram, transfer, 0)) {
        const gpr second = ADD32(transfer, EARLY_TRANSFER_BLOCKS + EARLY_BLOCK_SIZE);
        MEM_H(TRANSFER_BLOCK, transfer) = 1;
        MEM_W(TRANSFER_SECTOR, transfer) = -1;
        MEM_W(EARLY_BLOCK_BUFFER, second) =
            (int32_t)SUB32(MEM_W(EARLY_BLOCK_BUFFER, second), MEM_W(EARLY_BLOCK_SECTOR_SIZE, second));
    } else {
        acknowledge_transfer(rdram);
    }
    const int32_t size = (int32_t)((uint32_t)MEM_W(EARLY_BLOCK_SECTOR_SIZE, block) * DISK_CORRECTION_SECTORS);
    start_dma(rdram, ctx, (SectorDma){DEVICE_READ, DISK_CORRECTION_BUFFER, MEM_W(EARLY_BLOCK_CORRECTION, block), size});
    MEM_W(EARLY_TRANSFER_ERROR, transfer) = EARLY_ERROR_NONE;
}

static int finish_first_block(uint8_t* rdram, recomp_context* ctx, gpr transfer) {
    const gpr first = ADD32(transfer, EARLY_TRANSFER_BLOCKS);
    if (MEM_W(EARLY_BLOCK_BAD_SECTORS, first) == 0) {
        const gpr correction = MEM_W(EARLY_BLOCK_CORRECTION, first);
        if ((ELEMENT_W(correction, 0) | ELEMENT_W(correction, 1) | ELEMENT_W(correction, 2) |
             ELEMENT_W(correction, 3)) != 0) {
            fail_transfer(rdram, ctx, transfer, EARLY_ERROR_SECTOR_COUNT);
            return 0;
        }
    }
    MEM_W(EARLY_TRANSFER_ERROR, transfer) = EARLY_ERROR_NONE;
    post_event(rdram, ctx);
    return 1;
}

static int check_sector_mode(uint8_t* rdram, recomp_context* ctx, gpr transfer, gpr block, int32_t status) {
    if ((int32_t)ADD32(MEM_W(EARLY_BLOCK_BAD_SECTORS, block), DISK_CORRECTION_LAG) < MEM_W(TRANSFER_SECTOR, transfer)) {
        fail_transfer(rdram, ctx, transfer, EARLY_ERROR_NONE);
        return 0;
    }
    if (!(status & DISK_STATUS_DATA_REQUEST)) {
        fail_transfer(rdram, ctx, transfer, EARLY_ERROR_UNREADABLE);
        return 0;
    }
    return 1;
}

static void read_sector(uint8_t* rdram, recomp_context* ctx, gpr transfer, gpr block, int32_t status) {
    if (MEM_HU(TRANSFER_MODE, transfer) == DISK_MODE_SECTORS) {
        if (!check_sector_mode(rdram, ctx, transfer, block, status)) return;
    } else {
        advance_buffer(rdram, block);
    }
    if (!accept_sector(rdram, transfer, block)) {
        fail_transfer(rdram, ctx, transfer, EARLY_ERROR_UNREADABLE);
        return;
    }
    if (status & DISK_STATUS_CORRECTION) {
        read_correction(rdram, ctx, transfer, block);
        return;
    }
    const int second_started = MEM_W(TRANSFER_SECTOR, transfer) == -1 && is_two_block_transfer(rdram, transfer, 1);
    if (second_started && !finish_first_block(rdram, ctx, transfer)) return;
    MEM_W(TRANSFER_SECTOR, transfer) = MEM_W(TRANSFER_SECTOR, transfer) + 1;
    const int past_end = MEM_W(TRANSFER_SECTOR, transfer) >= DISK_BLOCK_SECTORS;
    if (past_end != !(status & DISK_STATUS_DATA_REQUEST)) {
        fail_transfer(rdram, ctx, transfer, EARLY_ERROR_SECTOR_COUNT);
        return;
    }
    if (past_end) return;
    transfer_sector(rdram, ctx, block, DEVICE_READ);
    MEM_W(EARLY_TRANSFER_ERROR, transfer) = EARLY_ERROR_NONE;
}

static void abandon_dma(uint8_t* rdram, recomp_context* ctx, gpr transfer) {
    GLOBAL_W(PI_STATUS_REGISTER) = PI_RESET_CONTROLLER | PI_CLEAR_INTERRUPT;
    wait_for_device(rdram);
    if (GLOBAL_W(DISK_STATUS) & DISK_STATUS_MECHANISM) {
        write_control(rdram, transfer, DISK_CONTROL_ACKNOWLEDGE_MECHANISM);
    }
    fail_transfer(rdram, ctx, transfer, EARLY_ERROR_RESET);
}

static int handle_interrupt(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_W(DISK_PRESENT) == 0) return 0;
    const gpr transfer = current_transfer(rdram);
    const gpr block = ADD32(transfer, EARLY_TRANSFER_BLOCKS + MEM_HU(TRANSFER_BLOCK, transfer) * EARLY_BLOCK_SIZE);
    if (GLOBAL_W(PI_STATUS_REGISTER) & PI_DMA_BUSY) {
        abandon_dma(rdram, ctx, transfer);
        return 1;
    }
    wait_for_device(rdram);
    const int32_t status = GLOBAL_W(DISK_STATUS);
    if (status & DISK_STATUS_MECHANISM) {
        write_control(rdram, transfer, DISK_CONTROL_ACKNOWLEDGE_MECHANISM);
        MEM_W(EARLY_TRANSFER_ERROR, transfer) = EARLY_ERROR_NONE;
        return 0;
    }
    const int32_t command = MEM_W(TRANSFER_COMMAND, transfer);
    if (status & DISK_STATUS_BUFFER_ERROR) {
        fail_transfer(rdram, ctx, transfer, EARLY_ERROR_BUFFER);
    } else if (command == DISK_COMMAND_WRITE) {
        write_sector(rdram, ctx, transfer, block, status);
    } else if (command == DISK_COMMAND_READ) {
        read_sector(rdram, ctx, transfer, block, status);
    } else {
        fail_transfer(rdram, ctx, transfer, EARLY_ERROR_RESET);
    }
    return 1;
}

void aero_handle_early_disk_interrupt(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    ctx->r2 = handle_interrupt(rdram, ctx);
    ctx->r29 = caller_stack;
}

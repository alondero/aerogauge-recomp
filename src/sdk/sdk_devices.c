#include "sdk_kernel.h"
#include "../aero_guest_math.h"

enum {
    AUDIO_ADDRESS = 0x00,
    AUDIO_LENGTH = 0x04,
    AUDIO_CONTROL = 0x08,
    AUDIO_DAC_RATE = 0x10,
    AUDIO_BIT_RATE = 0x14,

    DP_START = 0x00,
    DP_END = 0x04,
    DP_STATUS = 0x0C,
};

void sdk_osVirtualToPhysical(uint8_t* rdram, recomp_context* ctx) {
    enum { SEGMENT_MASK = 0x1FFFFFFF };
    const uint32_t address = (uint32_t)ctx->r4;
    if (address >= (uint32_t)RDRAM_SEGMENT && address < (uint32_t)MAPPED_SEGMENT) {
        ctx->r2 = address & SEGMENT_MASK;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    sdk_call(rdram, ctx, AERO_ENTRY(aero_probe_translation_buffer));
    ctx->r29 = caller_stack;
}

void sdk_osAiSetFrequency(uint8_t* rdram, recomp_context* ctx) {
    enum { SLOWEST_DAC_RATE = 132, DAC_RATE_PER_BIT_RATE = 66, HIGHEST_BIT_RATE = 16 };
    const int32_t clock = GLOBAL_W(VIDEO_CLOCK);
    const uint32_t dac_rate = aero_float_to_u32((float)clock / aero_u32_to_float((uint32_t)ctx->r4) + 0.5f);
    if (dac_rate < SLOWEST_DAC_RATE) {
        ctx->r2 = -1;
        return;
    }
    const uint8_t wanted = (uint8_t)(dac_rate / DAC_RATE_PER_BIT_RATE);
    const int32_t bit_rate = wanted > HIGHEST_BIT_RATE ? HIGHEST_BIT_RATE : wanted;
    MEM_W(AUDIO_DAC_RATE, AUDIO_REGISTERS) = (int32_t)(dac_rate - 1);
    MEM_W(AUDIO_BIT_RATE, AUDIO_REGISTERS) = bit_rate - 1;
    MEM_W(AUDIO_CONTROL, AUDIO_REGISTERS) = 1;
    const int32_t divisor = (int32_t)dac_rate;
    const int32_t dividend = GLOBAL_W(VIDEO_CLOCK);
    if (divisor == -1 && dividend == INT32_MIN) do_break(AUDIO_FREQUENCY_OVERFLOW_TRAP);
    ctx->r2 = dividend / divisor;
}

void sdk_osAiSetNextBuffer(uint8_t* rdram, recomp_context* ctx) {
    enum { PAGE = 0x2000 };
    const gpr buffer = ctx->r4;
    const gpr size = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const gpr sent = GLOBAL_BU(AUDIO_BUFFER_AT_PAGE_END) != 0 ? SUB32(buffer, PAGE) : buffer;
    GLOBAL_B(AUDIO_BUFFER_AT_PAGE_END) = aero_japan ? (ADD32(buffer, size) & (2 * PAGE - 1)) == PAGE
                                                       : (ADD32(buffer, size) & (PAGE - 1)) == 0;
    if (sdk_call(rdram, ctx, AERO_ENTRY(aero_is_audio_full)) != 0) {
        ctx->r2 = DEVICE_FAILED;
    } else {
        const gpr physical = sdk_call_1(rdram, ctx, AERO_ENTRY(osVirtualToPhysical), sent);
        MEM_W(AUDIO_ADDRESS, AUDIO_REGISTERS) = (int32_t)physical;
        MEM_W(AUDIO_LENGTH, AUDIO_REGISTERS) = (int32_t)size;
        ctx->r2 = 0;
    }
    ctx->r29 = caller_stack;
}

void sdk_osAiGetLength(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = MEM_W(AUDIO_LENGTH, AUDIO_REGISTERS); }

void sdk_osPiStartDma(uint8_t* rdram, recomp_context* ctx) {
    const gpr request = ctx->r4;
    enum { PRIORITY_HIGH = 1 };
    const int32_t priority = (int32_t)ctx->r5;
    const int32_t memory = MEM_W(STACK_ARGUMENT(4), ctx->r29);
    const int32_t size = MEM_W(STACK_ARGUMENT(5), ctx->r29);
    const int32_t queue = MEM_W(STACK_ARGUMENT(6), ctx->r29);
    if (MEM_W(MANAGER_ACTIVE, CARTRIDGE_MANAGER) == 0) {
        ctx->r2 = DEVICE_FAILED;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    MEM_H(REQUEST_TYPE, request) = ctx->r6 == DEVICE_READ ? REQUEST_CARTRIDGE_READ : REQUEST_CARTRIDGE_WRITE;
    MEM_B(REQUEST_PRIORITY, request) = (int8_t)priority;
    MEM_W(REQUEST_REPLY_QUEUE, request) = queue;
    MEM_W(REQUEST_MEMORY, request) = memory;
    MEM_W(REQUEST_DEVICE_ADDRESS, request) = (int32_t)ctx->r7;
    MEM_W(REQUEST_SIZE, request) = size;
    MEM_W(REQUEST_DEVICE, request) = 0;
    const gpr commands = sdk_call(rdram, ctx, AERO_ENTRY(aero_cartridge_command_queue));
    sdk_call_3(rdram, ctx, priority == PRIORITY_HIGH ? AERO_ENTRY(osJamMesg) : AERO_ENTRY(osSendMesg), commands,
               request, OS_MESG_NOBLOCK);
    ctx->r29 = caller_stack;
}

void sdk_osCreatePiManager(uint8_t* rdram, recomp_context* ctx) {
    enum { TRANSFER_FINISHED = 0x22222222 };
    const gpr manager = CARTRIDGE_MANAGER;
    const int32_t priority = (int32_t)ctx->r4;
    const gpr commands = ctx->r5;
    if (MEM_W(MANAGER_ACTIVE, manager) != 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    sdk_call_3(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), commands, ctx->r6, ctx->r7);
    sdk_call_3(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), CARTRIDGE_EVENTS, CARTRIDGE_EVENT_MESSAGE, 1);
    if (GLOBAL_W(CARTRIDGE_READY) == 0) sdk_call(rdram, ctx, AERO_ENTRY(aero_create_cartridge_lock));
    sdk_call_3(rdram, ctx, AERO_ENTRY(osSetEventMesg), OS_EVENT_PI, CARTRIDGE_EVENTS, TRANSFER_FINISHED);
    const int32_t previous = raise_priority(rdram, ctx, priority);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(MANAGER_ACTIVE, manager) = 1;
    MEM_W(MANAGER_THREAD, manager) = (int32_t)CARTRIDGE_THREAD;
    MEM_W(MANAGER_EVENT_QUEUE, manager) = (int32_t)CARTRIDGE_EVENTS;
    MEM_W(MANAGER_COMMAND_QUEUE, manager) = (int32_t)commands;
    MEM_W(MANAGER_ACCESS_QUEUE, manager) = (int32_t)CARTRIDGE_QUEUE;
    MEM_W(MANAGER_CARTRIDGE_DMA, manager) = (int32_t)AERO_GUEST_ENTRY(aero_start_cartridge_dma);
    MEM_W(MANAGER_DEVICE_DMA, manager) = (int32_t)AERO_GUEST_ENTRY(aero_start_device_dma);
    create_manager_thread(
        rdram, ctx,
        (ManagerThread){CARTRIDGE_THREAD, CARTRIDGE_STACK, AERO_ENTRY(aero_run_cartridge_manager), manager, priority});
    sdk_call_1(rdram, ctx, AERO_ENTRY(osStartThread), CARTRIDGE_THREAD);
    restore_interrupts(rdram, ctx, status);
    return_to_priority(rdram, ctx, previous);
    ctx->r29 = caller_stack;
}

enum {
    SP_HEADER = 0x04000FC0,
    SP_CODE = 0x04001000,
    SP_LOAD_STATUS = 0x2B00,
    SP_START_STATUS = 0x125,
    SP_YIELD_STATUS = 0x400,
    SP_STATUS_YIELD_REQUESTED = 0x80,
    SP_STATUS_YIELDED = 0x100,
};

static void resume_yielded_task(uint8_t* rdram, gpr task, gpr loaded) {
    enum { SAVED_CODE_ADDRESS = 0xBFC };
    MEM_W(TASK_CODE_DATA, loaded) = MEM_W(TASK_YIELD_DATA, loaded);
    MEM_W(TASK_CODE_DATA_SIZE, loaded) = MEM_W(TASK_YIELD_DATA_SIZE, loaded);
    MEM_W(TASK_FLAGS, task) = MEM_W(TASK_FLAGS, task) & ~TASK_YIELDED;
    if (!(MEM_W(TASK_FLAGS, loaded) & TASK_LOADABLE)) return;
    const uint32_t saved = (uint32_t)MEM_W(TASK_YIELD_DATA, task) + SAVED_CODE_ADDRESS;
    MEM_W(TASK_CODE, loaded) = POINTEE_W(uncached_address(saved));
}

static void load_sp_memory(uint8_t* rdram, recomp_context* ctx, gpr target, gpr source, gpr size) {
    do {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_start_sp_dma), DEVICE_WRITE, target, source, size);
    } while ((int32_t)ctx->r2 == DEVICE_FAILED);
}

static void wait_for_sp(uint8_t* rdram, recomp_context* ctx) {
    while (sdk_call(rdram, ctx, AERO_ENTRY(aero_is_sp_busy)) != 0) {}
}

void sdk_osSpTaskLoad(uint8_t* rdram, recomp_context* ctx) {
    const gpr task = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x20, 0x28));
    const gpr loaded = sdk_call_1(rdram, ctx, AERO_ENTRY(aero_copy_task_for_hardware), task);
    if (MEM_W(TASK_FLAGS, loaded) & TASK_YIELDED) resume_yielded_task(rdram, task, loaded);
    sdk_call_2(rdram, ctx, AERO_ENTRY(osWritebackDCache), loaded, TASK_SIZE);
    sdk_call_1(rdram, ctx, AERO_ENTRY(aero_set_sp_status), SP_LOAD_STATUS);
    while ((int32_t)sdk_call_1(rdram, ctx, AERO_ENTRY(aero_set_sp_program_counter), SP_CODE) == DEVICE_FAILED) {}
    load_sp_memory(rdram, ctx, SP_HEADER, loaded, TASK_SIZE);
    wait_for_sp(rdram, ctx);
    load_sp_memory(rdram, ctx, SP_CODE, MEM_W(TASK_BOOT, loaded), MEM_W(TASK_BOOT_SIZE, loaded));
    ctx->r29 = caller_stack;
}

void sdk_osSpTaskStartGo(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    wait_for_sp(rdram, ctx);
    sdk_call_1(rdram, ctx, AERO_ENTRY(aero_set_sp_status), SP_START_STATUS);
    ctx->r29 = caller_stack;
}

void sdk_osSpTaskYield(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    sdk_call_1(rdram, ctx, AERO_ENTRY(aero_set_sp_status), SP_YIELD_STATUS);
    ctx->r29 = caller_stack;
}

void sdk_osSpTaskYielded(uint8_t* rdram, recomp_context* ctx) {
    const gpr task = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const uint32_t status = (uint32_t)sdk_call(rdram, ctx, AERO_ENTRY(aero_get_sp_status));
    const int32_t yielded = (status & SP_STATUS_YIELDED) != 0 ? TASK_YIELDED : 0;
    if (status & SP_STATUS_YIELD_REQUESTED) {
        MEM_W(TASK_FLAGS, task) = (MEM_W(TASK_FLAGS, task) | yielded) & ~TASK_DP_WAIT;
    }
    ctx->r2 = yielded;
    ctx->r29 = caller_stack;
}

void sdk_osDpSetNextBuffer(uint8_t* rdram, recomp_context* ctx) {
    enum { CLEAR_BUFFER_IN_MEMORY = 1, BUFFER_IN_SP_MEMORY = 1 };
    const gpr buffer = ctx->r4;
    const uint32_t size = (uint32_t)ctx->r7;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    if (sdk_call(rdram, ctx, AERO_ENTRY(aero_is_dp_busy)) != 0) {
        ctx->r2 = DEVICE_FAILED;
    } else {
        MEM_W(DP_STATUS, DP_REGISTERS) = CLEAR_BUFFER_IN_MEMORY;
        while (MEM_W(DP_STATUS, DP_REGISTERS) & BUFFER_IN_SP_MEMORY) {}
        const gpr start = sdk_call_1(rdram, ctx, AERO_ENTRY(osVirtualToPhysical), buffer);
        MEM_W(DP_START, DP_REGISTERS) = (int32_t)start;
        const gpr end = sdk_call_1(rdram, ctx, AERO_ENTRY(osVirtualToPhysical), buffer);
        MEM_W(DP_END, DP_REGISTERS) = S32((uint32_t)end + size);
        ctx->r2 = 0;
    }
    ctx->r29 = caller_stack;
}

static void enable_serial_interface(uint8_t* rdram, recomp_context* ctx, gpr word) {
    enum { SERIAL_CONTROL = 0x1FC007FC, BOOT_FINISHED = 8 };
    while (sdk_call_2(rdram, ctx, AERO_ENTRY(aero_read_serial_word), SERIAL_CONTROL, word) != 0) {}
    while (sdk_call_2(rdram, ctx, AERO_ENTRY(aero_write_serial_word), SERIAL_CONTROL,
                      POINTEE_W(word) | BOOT_FINISHED) != 0) {}
}

static void install_exception_vectors(uint8_t* rdram, recomp_context* ctx) {
    enum { PREAMBLE_WORDS = 4, VECTORS = 4, VECTOR_SPACING = 0x80, VECTOR_AREA = 0x190 };
    const gpr vectors = RDRAM_SEGMENT;
    for (int32_t vector = 0; vector < VECTORS; ++vector) {
        for (int32_t word = 0; word < PREAMBLE_WORDS; ++word) {
            MEM_W(vector * VECTOR_SPACING + word * WORD_SIZE, vectors) = ELEMENT_W(EXCEPTION_PREAMBLE, word);
        }
    }
    sdk_call_2(rdram, ctx, AERO_ENTRY(osWritebackDCache), vectors, VECTOR_AREA);
    sdk_call_2(rdram, ctx, AERO_ENTRY(aero_invalidate_instruction_cache), vectors, VECTOR_AREA);
    sdk_call(rdram, ctx, AERO_ENTRY(aero_map_debug_translation_entry));
}

static void find_clock_rate(uint8_t* rdram, recomp_context* ctx, gpr word) {
    enum { HEADER_CLOCK_RATE = 4, CLOCK_RATE_MASK = ~0xF };
    sdk_call_2(rdram, ctx, AERO_ENTRY(aero_read_cartridge_word), HEADER_CLOCK_RATE, word);
    const int32_t rate = POINTEE_W(word) & CLOCK_RATE_MASK;
    POINTEE_W(word) = rate;
    if (rate != 0) sdk_store_u64(rdram, COUNTER_CLOCK_RATE, 0, (uint32_t)rate);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_multiply_u64), GLOBAL_W(COUNTER_CLOCK_RATE),
                    MEM_W(U64_LOW, COUNTER_CLOCK_RATE), 0, 3);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_divide_u64), ctx->r2, ctx->r3, 0, 4);
    GLOBAL_W(COUNTER_CLOCK_RATE) = (int32_t)ctx->r2;
    MEM_W(U64_LOW, COUNTER_CLOCK_RATE) = (int32_t)ctx->r3;
}

static void select_video_clock(uint8_t* rdram) {
    GLOBAL_W(VIDEO_CLOCK) = video_clock_for(GLOBAL_W(TV_TYPE));
}

static void find_disk_drive(uint8_t* rdram, recomp_context* ctx) {
    enum { DRIVE_ID = 0xFFFF, INTERRUPT_CARTRIDGE = 1 };
    while (GLOBAL_W(PI_STATUS_REGISTER) & PI_BUSY) {}
    const int present = (GLOBAL_W(DISK_STATUS) & DRIVE_ID) == 0;
    GLOBAL_W(DISK_PRESENT) = present;
    if (present) {
        sdk_call_2(rdram, ctx, AERO_ENTRY_JP(aero_set_interrupt_handler), INTERRUPT_CARTRIDGE,
                   (gpr)(int32_t)AERO_ENTRY_JP(aero_handle_early_disk_interrupt));
    }
}

void sdk___osInitialize_common(uint8_t* rdram, recomp_context* ctx) {
    enum { ENABLE_FLOAT = 0x20000000, RESET_SURVIVING_BYTES = 0x40 };
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x38, 0x40));
    const gpr clock_word = ADD32(ctx->r29, AERO_BRANCH(0x30, 0x38));
    POINTEE_W(clock_word) = 0;
    GLOBAL_W(SDK_STARTED) = 1;
    const gpr status = sdk_call(rdram, ctx, AERO_ENTRY(aero_get_status_register));
    sdk_call_1(rdram, ctx, AERO_ENTRY(aero_set_status_register), S32((uint32_t)status | ENABLE_FLOAT));
    sdk_call_1(rdram, ctx, AERO_ENTRY(aero_exchange_float_status), DEFAULT_FLOAT_STATUS);
    enable_serial_interface(rdram, ctx, ADD32(ctx->r29, AERO_BRANCH(0x34, 0x3C)));
    install_exception_vectors(rdram, ctx);
    find_clock_rate(rdram, ctx, clock_word);
    if (GLOBAL_W(WARM_RESET) == 0) {
        sdk_call_2(rdram, ctx, AERO_ENTRY(aero_clear_memory), RESET_SURVIVING_MEMORY, RESET_SURVIVING_BYTES);
    }
    if (aero_japan) find_disk_drive(rdram, ctx);
    else select_video_clock(rdram);
    ctx->r29 = caller_stack;
}

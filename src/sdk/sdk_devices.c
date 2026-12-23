#include "sdk_kernel.h"
#include "../aero_guest_math.h"

#define PROBE_TLB               AERO_ADDR(0x800712F0u, 0x80071610u)
#define IS_AUDIO_FULL           AERO_ADDR(0x800713B0u, 0x800716D0u)
#define CARTRIDGE_COMMAND_QUEUE AERO_ADDR(0x80070830u, 0x80070A10u)
#define CREATE_CARTRIDGE_LOCK   AERO_ADDR(0x80078C40u, 0x80079020u)
#define RUN_CARTRIDGE_MANAGER   AERO_ADDR(0x80079010u, 0x800792A0u)
#define START_CARTRIDGE_DMA     AERO_GUEST(0x80078D00u, 0x800790E0u)
#define START_DEVICE_DMA        AERO_GUEST(0x80078DE0u, 0x800791C0u)

#define AUDIO_BUFFER_AT_PAGE_END AERO_GUEST(0x80092E50u, 0x80090DA0u)
#define CARTRIDGE_MANAGER        AERO_GUEST(0x80094840u, 0x80092320u)
#define CARTRIDGE_READY          AERO_GUEST(0x80094C60u, 0x80092730u)
#define CARTRIDGE_THREAD         AERO_GUEST(0x801AC120u, 0x801A8F00u)
#define CARTRIDGE_STACK          AERO_GUEST(0x801AC2D0u, 0x801A90B0u)
#define CARTRIDGE_EVENTS         AERO_GUEST(0x801AD2D0u, 0x801AA0B0u)
#define CARTRIDGE_EVENT_MESSAGE  AERO_GUEST(0x801AD2E8u, 0x801AA0C8u)
#define CARTRIDGE_ACCESS         AERO_GUEST(0x801AD498u, 0x801AB178u)

#define COPY_TASK          AERO_ADDR(0x8006FED0u, 0x800703D0u)
#define GET_SP_STATUS      AERO_ADDR(0x80078350u, 0x80078BC0u)
#define SET_SP_STATUS      AERO_ADDR(0x800786F0u, 0x80078EE0u)
#define SET_SP_PC          AERO_ADDR(0x80078700u, 0x80078EF0u)
#define START_SP_DMA       AERO_ADDR(0x80078740u, 0x80078F30u)
#define IS_SP_BUSY         AERO_ADDR(0x800787D0u, 0x80078FC0u)
#define IS_DP_BUSY         AERO_ADDR(0x80078800u, 0x80078FF0u)

#define AUDIO_REGISTERS    AERO_GUEST(0xA4500000u, 0xA4500000u)
#define DP_REGISTERS       AERO_GUEST(0xA4100000u, 0xA4100000u)
#define PI_STATUS          AERO_GUEST(0xA4600010u, 0xA4600010u)
#define DISK_STATUS        AERO_GUEST(0xA5000508u, 0xA5000508u)

#define SDK_STARTED            AERO_GUEST(0x801AC110u, 0x801A7C50u)
#define EXCEPTION_PREAMBLE     AERO_GUEST(0x800708A0u, 0x80070A80u)
#define DISK_PRESENT           AERO_GUEST(0x800915D0u, 0x800915D0u)
#define DISK_INTERRUPT_HANDLER 0x80077350u
#define SET_INTERRUPT_HANDLER  0x80077300u
#define GET_STATUS             AERO_ADDR(0x80078840u, 0x80077040u)
#define SET_STATUS             AERO_ADDR(0x80078830u, 0x80077030u)
#define EXCHANGE_FLOAT_STATUS  AERO_ADDR(0x80078850u, 0x80077050u)
#define READ_SERIAL_WORD       AERO_ADDR(0x80078860u, 0x80077060u)
#define WRITE_SERIAL_WORD      AERO_ADDR(0x800788B0u, 0x800770B0u)
#define INVALIDATE_CODE        AERO_ADDR(0x80078900u, 0x80077180u)
#define CLEAR_TLB              AERO_ADDR(0x80078980u, 0x80077200u)
#define READ_CARTRIDGE_WORD    AERO_ADDR(0x800789E0u, 0x80077260u)
#define CLEAR_MEMORY           AERO_ADDR(0x8006C4A0u, 0x8006D260u)

enum {
    DEVICE_BUSY = -1,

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
    if (address >= 0x80000000u && address < 0xC0000000u) {
        ctx->r2 = address & SEGMENT_MASK;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    sdk_call(rdram, ctx, PROBE_TLB);
    ctx->r29 = caller_stack;
}

void sdk_osAiSetFrequency(uint8_t* rdram, recomp_context* ctx) {
    enum { SLOWEST_DAC_RATE = 132, DAC_RATE_PER_BIT_RATE = 66, HIGHEST_BIT_RATE = 16 };
    const int32_t clock = MEM_W(0, VIDEO_CLOCK);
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
    const int32_t dividend = MEM_W(0, VIDEO_CLOCK);
    if (divisor == -1 && dividend == INT32_MIN) do_break(AERO_ADDR(0x80067AE4u, 0x80068574u));
    ctx->r2 = dividend / divisor;
}

void sdk_osAiSetNextBuffer(uint8_t* rdram, recomp_context* ctx) {
    enum { PAGE = 0x2000 };
    const gpr buffer = ctx->r4;
    const gpr size = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const gpr sent = MEM_BU(0, AUDIO_BUFFER_AT_PAGE_END) != 0 ? SUB32(buffer, PAGE) : buffer;
    MEM_B(0, AUDIO_BUFFER_AT_PAGE_END) = aero_japan ? (ADD32(buffer, size) & (2 * PAGE - 1)) == PAGE
                                                       : (ADD32(buffer, size) & (PAGE - 1)) == 0;
    if (sdk_call(rdram, ctx, IS_AUDIO_FULL) != 0) {
        ctx->r2 = DEVICE_BUSY;
    } else {
        const gpr physical = sdk_call_1(rdram, ctx, SDK_OS_VIRTUAL_TO_PHYSICAL, sent);
        MEM_W(AUDIO_ADDRESS, AUDIO_REGISTERS) = (int32_t)physical;
        MEM_W(AUDIO_LENGTH, AUDIO_REGISTERS) = (int32_t)size;
        ctx->r2 = 0;
    }
    ctx->r29 = caller_stack;
}

void sdk_osAiGetLength(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = MEM_W(AUDIO_LENGTH, AUDIO_REGISTERS); }

enum {
    REQUEST_TYPE = 0x00,
    REQUEST_PRIORITY = 0x02,
    REQUEST_QUEUE = 0x04,
    REQUEST_MEMORY = 0x08,
    REQUEST_ADDRESS = 0x0C,
    REQUEST_SIZE = 0x10,
    REQUEST_DEVICE = 0x14,
    REQUEST_READ = 0x0B,
    REQUEST_WRITE = 0x0C,
    PRIORITY_HIGH = 1,
};

void sdk_osPiStartDma(uint8_t* rdram, recomp_context* ctx) {
    const gpr request = ctx->r4;
    const int32_t priority = (int32_t)ctx->r5;
    const int32_t memory = MEM_W(0x10, ctx->r29);
    const int32_t size = MEM_W(0x14, ctx->r29);
    const int32_t queue = MEM_W(0x18, ctx->r29);
    if (MEM_W(MANAGER_ACTIVE, CARTRIDGE_MANAGER) == 0) {
        ctx->r2 = DEVICE_BUSY;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    MEM_H(REQUEST_TYPE, request) = ctx->r6 == 0 ? REQUEST_READ : REQUEST_WRITE;
    MEM_B(REQUEST_PRIORITY, request) = (int8_t)priority;
    MEM_W(REQUEST_QUEUE, request) = queue;
    MEM_W(REQUEST_MEMORY, request) = memory;
    MEM_W(REQUEST_ADDRESS, request) = (int32_t)ctx->r7;
    MEM_W(REQUEST_SIZE, request) = size;
    MEM_W(REQUEST_DEVICE, request) = 0;
    const gpr commands = sdk_call(rdram, ctx, CARTRIDGE_COMMAND_QUEUE);
    sdk_call_3(rdram, ctx, priority == PRIORITY_HIGH ? SDK_OS_JAM_MESG : SDK_OS_SEND_MESG, commands, request,
               OS_MESG_NOBLOCK);
    ctx->r29 = caller_stack;
}

void sdk_osCreatePiManager(uint8_t* rdram, recomp_context* ctx) {
    enum { EVENT_CARTRIDGE = 8, TRANSFER_FINISHED = 0x22222222 };
    const gpr manager = CARTRIDGE_MANAGER;
    const int32_t priority = (int32_t)ctx->r4;
    const gpr commands = ctx->r5;
    if (MEM_W(MANAGER_ACTIVE, manager) != 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    sdk_call_3(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, commands, ctx->r6, ctx->r7);
    sdk_call_3(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, CARTRIDGE_EVENTS, CARTRIDGE_EVENT_MESSAGE, 1);
    if (MEM_W(0, CARTRIDGE_READY) == 0) sdk_call(rdram, ctx, CREATE_CARTRIDGE_LOCK);
    sdk_call_3(rdram, ctx, SDK_OS_SET_EVENT_MESG, EVENT_CARTRIDGE, CARTRIDGE_EVENTS, TRANSFER_FINISHED);
    const int32_t previous = raise_priority(rdram, ctx, priority);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(MANAGER_ACTIVE, manager) = 1;
    MEM_W(MANAGER_THREAD, manager) = (int32_t)CARTRIDGE_THREAD;
    MEM_W(MANAGER_EVENT_QUEUE, manager) = (int32_t)CARTRIDGE_EVENTS;
    MEM_W(MANAGER_COMMAND_QUEUE, manager) = (int32_t)commands;
    MEM_W(MANAGER_ACCESS_QUEUE, manager) = (int32_t)CARTRIDGE_ACCESS;
    MEM_W(MANAGER_DMA, manager) = (int32_t)START_CARTRIDGE_DMA;
    MEM_W(MANAGER_DEVICE_DMA, manager) = (int32_t)START_DEVICE_DMA;
    create_manager_thread(rdram, ctx,
                          (ManagerThread){CARTRIDGE_THREAD, CARTRIDGE_STACK, RUN_CARTRIDGE_MANAGER, manager, priority});
    sdk_call_1(rdram, ctx, SDK_OS_START_THREAD, CARTRIDGE_THREAD);
    restore_interrupts(rdram, ctx, status);
    return_to_priority(rdram, ctx, previous);
    ctx->r29 = caller_stack;
}

enum {
    TASK_FLAGS = 0x04,
    TASK_BOOT = 0x08,
    TASK_BOOT_SIZE = 0x0C,
    TASK_CODE = 0x10,
    TASK_DATA = 0x18,
    TASK_DATA_SIZE = 0x1C,
    TASK_YIELD_DATA = 0x38,
    TASK_YIELD_SIZE = 0x3C,
    TASK_HEADER_SIZE = 0x40,

    TASK_YIELDED = 0x1,
    TASK_DP_WAIT = 0x2,
    TASK_LOADABLE = 0x4,

    SP_HEADER = 0x04000FC0,
    SP_CODE = 0x04001000,
    SP_LOAD_STATUS = 0x2B00,
    SP_START_STATUS = 0x125,
    SP_YIELD_STATUS = 0x400,
    SP_STATUS_YIELD_REQUESTED = 0x80,
    SP_STATUS_YIELDED = 0x100,
};

static void resume_yielded_task(uint8_t* rdram, gpr task, gpr loaded) {
    enum { SAVED_CODE = 0xBFC };
    MEM_W(TASK_DATA, loaded) = MEM_W(TASK_YIELD_DATA, loaded);
    MEM_W(TASK_DATA_SIZE, loaded) = MEM_W(TASK_YIELD_SIZE, loaded);
    MEM_W(TASK_FLAGS, task) = MEM_W(TASK_FLAGS, task) & ~TASK_YIELDED;
    if (!(MEM_W(TASK_FLAGS, loaded) & TASK_LOADABLE)) return;
    const uint32_t saved = (uint32_t)MEM_W(TASK_YIELD_DATA, task) + SAVED_CODE;
    MEM_W(TASK_CODE, loaded) = MEM_W(0, (gpr)(int32_t)(saved | 0xA0000000u));
}

static void load_sp_memory(uint8_t* rdram, recomp_context* ctx, gpr target, gpr source, gpr size) {
    enum { TO_SP = 1 };
    do {
        aero_guest_call(rdram, ctx, START_SP_DMA, TO_SP, target, source, size);
    } while ((int32_t)ctx->r2 == DEVICE_BUSY);
}

static void wait_for_sp(uint8_t* rdram, recomp_context* ctx) {
    while (sdk_call(rdram, ctx, IS_SP_BUSY) != 0) {}
}

void sdk_osSpTaskLoad(uint8_t* rdram, recomp_context* ctx) {
    const gpr task = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x20, 0x28));
    const gpr loaded = sdk_call_1(rdram, ctx, COPY_TASK, task);
    if (MEM_W(TASK_FLAGS, loaded) & TASK_YIELDED) resume_yielded_task(rdram, task, loaded);
    sdk_call_2(rdram, ctx, SDK_OS_WRITEBACK_D_CACHE, loaded, TASK_HEADER_SIZE);
    sdk_call_1(rdram, ctx, SET_SP_STATUS, SP_LOAD_STATUS);
    while ((int32_t)sdk_call_1(rdram, ctx, SET_SP_PC, SP_CODE) == DEVICE_BUSY) {}
    load_sp_memory(rdram, ctx, SP_HEADER, loaded, TASK_HEADER_SIZE);
    wait_for_sp(rdram, ctx);
    load_sp_memory(rdram, ctx, SP_CODE, MEM_W(TASK_BOOT, loaded), MEM_W(TASK_BOOT_SIZE, loaded));
    ctx->r29 = caller_stack;
}

void sdk_osSpTaskStartGo(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    wait_for_sp(rdram, ctx);
    sdk_call_1(rdram, ctx, SET_SP_STATUS, SP_START_STATUS);
    ctx->r29 = caller_stack;
}

void sdk_osSpTaskYield(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    sdk_call_1(rdram, ctx, SET_SP_STATUS, SP_YIELD_STATUS);
    ctx->r29 = caller_stack;
}

void sdk_osSpTaskYielded(uint8_t* rdram, recomp_context* ctx) {
    const gpr task = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const uint32_t status = (uint32_t)sdk_call(rdram, ctx, GET_SP_STATUS);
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
    if (sdk_call(rdram, ctx, IS_DP_BUSY) != 0) {
        ctx->r2 = DEVICE_BUSY;
    } else {
        MEM_W(DP_STATUS, DP_REGISTERS) = CLEAR_BUFFER_IN_MEMORY;
        while (MEM_W(DP_STATUS, DP_REGISTERS) & BUFFER_IN_SP_MEMORY) {}
        const gpr start = sdk_call_1(rdram, ctx, SDK_OS_VIRTUAL_TO_PHYSICAL, buffer);
        MEM_W(DP_START, DP_REGISTERS) = (int32_t)start;
        const gpr end = sdk_call_1(rdram, ctx, SDK_OS_VIRTUAL_TO_PHYSICAL, buffer);
        MEM_W(DP_END, DP_REGISTERS) = S32((uint32_t)end + size);
        ctx->r2 = 0;
    }
    ctx->r29 = caller_stack;
}

static void enable_serial_interface(uint8_t* rdram, recomp_context* ctx, gpr word) {
    enum { SERIAL_CONTROL = 0x1FC007FC, BOOT_FINISHED = 8 };
    while (sdk_call_2(rdram, ctx, READ_SERIAL_WORD, SERIAL_CONTROL, word) != 0) {}
    while (sdk_call_2(rdram, ctx, WRITE_SERIAL_WORD, SERIAL_CONTROL, MEM_W(0, word) | BOOT_FINISHED) != 0) {}
}

static void install_exception_vectors(uint8_t* rdram, recomp_context* ctx) {
    enum { PREAMBLE_WORDS = 4, VECTORS = 4, VECTOR_SPACING = 0x80, VECTOR_AREA = 0x190 };
    const gpr vectors = AERO_GUEST(0x80000000u, 0x80000000u);
    for (int32_t vector = 0; vector < VECTORS; ++vector) {
        for (int32_t word = 0; word < PREAMBLE_WORDS; ++word) {
            MEM_W(vector * VECTOR_SPACING + word * 4, vectors) = MEM_W(word * 4, EXCEPTION_PREAMBLE);
        }
    }
    sdk_call_2(rdram, ctx, SDK_OS_WRITEBACK_D_CACHE, vectors, VECTOR_AREA);
    sdk_call_2(rdram, ctx, INVALIDATE_CODE, vectors, VECTOR_AREA);
    sdk_call(rdram, ctx, CLEAR_TLB);
}

static void find_clock_rate(uint8_t* rdram, recomp_context* ctx, gpr word) {
    enum { HEADER_CLOCK_RATE = 4, CLOCK_RATE_MASK = ~0xF };
    sdk_call_2(rdram, ctx, READ_CARTRIDGE_WORD, HEADER_CLOCK_RATE, word);
    const int32_t rate = MEM_W(0, word) & CLOCK_RATE_MASK;
    MEM_W(0, word) = rate;
    if (rate != 0) sdk_store_u64(rdram, CLOCK_RATE, 0, (uint32_t)rate);
    aero_guest_call(rdram, ctx, MULTIPLY_U64, MEM_W(0, CLOCK_RATE), MEM_W(4, CLOCK_RATE), 0, 3);
    aero_guest_call(rdram, ctx, DIVIDE_U64, ctx->r2, ctx->r3, 0, 4);
    MEM_W(0, CLOCK_RATE) = (int32_t)ctx->r2;
    MEM_W(4, CLOCK_RATE) = (int32_t)ctx->r3;
}

static void select_video_clock(uint8_t* rdram) {
    enum { PAL = 0, MPAL = 2, PAL_CLOCK = 0x02F5B2D2, MPAL_CLOCK = 0x02E6025C, NTSC_CLOCK = 0x02E6D354 };
    const int32_t standard = MEM_W(0, AERO_GUEST(0x80000300u, 0x80000300u));
    MEM_W(0, VIDEO_CLOCK) = standard == PAL ? PAL_CLOCK : standard == MPAL ? MPAL_CLOCK : NTSC_CLOCK;
}

static void find_disk_drive(uint8_t* rdram, recomp_context* ctx) {
    enum { PI_BUSY = 0x3, DRIVE_ID = 0xFFFF, INTERRUPT_CARTRIDGE = 1 };
    while (MEM_W(0, PI_STATUS) & PI_BUSY) {}
    const int present = (MEM_W(0, DISK_STATUS) & DRIVE_ID) == 0;
    MEM_W(0, DISK_PRESENT) = present;
    if (present) {
        sdk_call_2(rdram, ctx, SET_INTERRUPT_HANDLER, INTERRUPT_CARTRIDGE, (gpr)(int32_t)DISK_INTERRUPT_HANDLER);
    }
}

void sdk___osInitialize_common(uint8_t* rdram, recomp_context* ctx) {
    enum { ENABLE_FLOAT = 0x20000000, FLOAT_STATUS = 0x01000800, WARM_RESET_STATE = 0x40 };
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x38, 0x40));
    const gpr clock_word = ADD32(ctx->r29, AERO_ADDR(0x30, 0x38));
    MEM_W(0, clock_word) = 0;
    MEM_W(0, SDK_STARTED) = 1;
    const gpr status = sdk_call(rdram, ctx, GET_STATUS);
    sdk_call_1(rdram, ctx, SET_STATUS, S32((uint32_t)status | ENABLE_FLOAT));
    sdk_call_1(rdram, ctx, EXCHANGE_FLOAT_STATUS, FLOAT_STATUS);
    enable_serial_interface(rdram, ctx, ADD32(ctx->r29, AERO_ADDR(0x34, 0x3C)));
    install_exception_vectors(rdram, ctx);
    find_clock_rate(rdram, ctx, clock_word);
    if (MEM_W(0, AERO_GUEST(0x8000030Cu, 0x8000030Cu)) == 0) {
        sdk_call_2(rdram, ctx, CLEAR_MEMORY, AERO_GUEST(0x8000031Cu, 0x8000031Cu), WARM_RESET_STATE);
    }
    if (aero_japan) find_disk_drive(rdram, ctx);
    else select_video_clock(rdram);
    ctx->r29 = caller_stack;
}

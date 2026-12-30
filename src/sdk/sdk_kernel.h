#ifndef SDK_KERNEL_H
#define SDK_KERNEL_H

#include "../aero_guest_sdk.h"

enum {
    THREAD_NEXT = 0x00,
    THREAD_PRIORITY = 0x04,
    THREAD_QUEUE = 0x08,
    THREAD_NEXT_ACTIVE = 0x0C,
    THREAD_STATE = 0x10,
    THREAD_FLAGS = 0x12,
    THREAD_ID = 0x14,
    THREAD_FLOAT_USED = 0x18,
    THREAD_ARGUMENT = 0x38,
    THREAD_STACK_POINTER = 0xF0,
    THREAD_RETURN_ADDRESS = 0x100,
    THREAD_STATUS_REGISTER = 0x118,
    THREAD_PROGRAM_COUNTER = 0x11C,
    THREAD_RCP_MASK = 0x128,
    THREAD_FLOAT_STATUS = 0x12C,

    FLOAT_FLUSH_SMALL_RESULTS = 0x01000000,
    FLOAT_TRAP_INVALID_OPERATION = 0x800,
    DEFAULT_FLOAT_STATUS = FLOAT_FLUSH_SMALL_RESULTS | FLOAT_TRAP_INVALID_OPERATION,

    THREAD_STOPPED = 1,
    THREAD_RUNNABLE = 2,
    THREAD_WAITING = 8,

    QUEUE_RECEIVERS = 0x00,
    QUEUE_SENDERS = 0x04,
    QUEUE_COUNT = 0x08,
    QUEUE_FIRST = 0x0C,
    QUEUE_CAPACITY = 0x10,
    QUEUE_MESSAGES = 0x14,
    QUEUE_MESSAGE_SIZE = 4,

    EVENT_QUEUE = 0x00,
    EVENT_MESSAGE = 0x04,
    EVENT_SIZE = 8,
    OS_EVENT_CARTRIDGE = 2,
    OS_EVENT_COUNTER = 3,
    OS_EVENT_SP = 4,
    OS_EVENT_VI = 7,
    OS_EVENT_PI = 8,
    OS_EVENT_DP = 9,
    OS_EVENT_RESET = 14,

    TIMER_NEXT = 0x00,
    TIMER_PREVIOUS = 0x04,
    TIMER_INTERVAL = 0x08,
    TIMER_REMAINING = 0x10,
    TIMER_QUEUE = 0x18,
    TIMER_MESSAGE = 0x1C,

    MANAGER_ACTIVE = 0x00,
    MANAGER_THREAD = 0x04,
    MANAGER_COMMAND_QUEUE = 0x08,
    MANAGER_EVENT_QUEUE = 0x0C,
    MANAGER_ACCESS_QUEUE = 0x10,
    MANAGER_CARTRIDGE_DMA = 0x14,
    MANAGER_DEVICE_DMA = 0x18,
    MANAGER_STACK_SIZE = 0x1000,

    REQUEST_TYPE = 0x00,
    REQUEST_PRIORITY = 0x02,
    REQUEST_REPLY_QUEUE = 0x04,
    REQUEST_MEMORY = 0x08,
    REQUEST_DEVICE_ADDRESS = 0x0C,
    REQUEST_SIZE = 0x10,
    REQUEST_DEVICE = 0x14,
    REQUEST_LOOPBACK = 10,
    REQUEST_CARTRIDGE_READ = 11,
    REQUEST_CARTRIDGE_WRITE = 12,
    REQUEST_VERTICAL_RETRACE = 13,
    REQUEST_COUNTER = 14,
    REQUEST_DEVICE_READ = 15,
    REQUEST_DEVICE_WRITE = 16,

    PRIORITY_UNCHANGED = -1,
    INTERRUPT_NONE = 0x000001,
    INTERRUPT_CARTRIDGE = 0x000C01,
    INTERRUPT_PI = 0x100401,

    DEVICE_FAILED = -1,
    DEVICE_READ = 0,
    DEVICE_WRITE = 1,
    PI_DMA_BUSY = 0x1,
    PI_IO_BUSY = 0x2,
    PI_BUSY = PI_DMA_BUSY | PI_IO_BUSY,
    PI_RESET_CONTROLLER = 0x1,
    PI_CLEAR_INTERRUPT = 0x2,

    SERIAL_BLOCK_WORDS = 16,
    SERIAL_PACKET_WORDS = 15,
    SERIAL_BLOCK_STATUS = 0x3C,
    SERIAL_BLOCK_SIZE = 0x40,
    PACKET_PADDING = 0xFF,
    PACKET_END = 0xFE,
    PACKET_STATUS = 0,
    PACKET_READ_BUTTONS = 1,
    PACKET_READ_PAK = 2,
    PACKET_WRITE_PAK = 3,
    PACKET_READ_EEPROM = 4,
    PACKET_WRITE_EEPROM = 5,
    PACKET_ERROR = 0x02,
    PACKET_ERROR_BITS = 0xC0,
    PACKET_SIZE = 8,
    PAK_PACKET_ADDRESS = 0x04,
    PAK_PACKET_DATA = 0x06,
    PAK_PACKET_CHECKSUM = 0x26,
    PAK_PACKET_SIZE = 0x28,
    PAK_BLOCK_SIZE = 0x20,
    EEPROM_SKIPPED_CHANNELS = 4,

    CHANNEL_TYPE = 0x00,
    CHANNEL_FLAGS = 0x02,
    CHANNEL_ERROR = 0x03,
    CHANNEL_STATUS_SIZE = 4,
    CHANNEL_PAK_PRESENT = 0x1,
    CHANNEL_PAK_CHANGED = 0x2,
    CHANNEL_CHECKSUM_FAILED = 0x4,

    READING_BUTTONS = 0x00,
    READING_STICK_X = 0x02,
    READING_STICK_Y = 0x03,
    READING_ERROR = 0x04,
    READING_SIZE = 6,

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
    DEVICE_TYPE_CARTRIDGE = 0,
    DEVICE_TYPE_DISK = 2,

    TRANSFER_COMMAND = 0x00,
    TRANSFER_MODE = 0x04,
    TRANSFER_BLOCK = 0x06,
    TRANSFER_SECTOR = 0x08,
    TRANSFER_CONTROL = 0x10,
    TRANSFER_BLOCKS = 0x18,
    TRANSFER_SIZE = 0x60,
    BLOCK_ERROR = 0x00,
    BLOCK_BUFFER = 0x04,
    BLOCK_CORRECTION = 0x08,
    BLOCK_SECTOR_SIZE = 0x0C,
    BLOCK_BAD_SECTORS = 0x10,
    BLOCK_BAD_LIST = 0x14,
    BLOCK_SIZE = 0x24,

    EARLY_TRANSFER_ERROR = 0x10,
    EARLY_TRANSFER_CONTROL = 0x14,
    EARLY_TRANSFER_BLOCKS = 0x1C,
    EARLY_TRANSFER_SIZE = 0x5C,
    EARLY_BLOCK_BUFFER = 0x00,
    EARLY_BLOCK_CORRECTION = 0x04,
    EARLY_BLOCK_SECTOR_SIZE = 0x08,
    EARLY_BLOCK_BAD_SECTORS = 0x0C,
    EARLY_BLOCK_BAD_LIST = 0x10,
    EARLY_BLOCK_SIZE = 0x20,

    DISK_COMMAND_READ = 0,
    DISK_COMMAND_WRITE = 1,
    DISK_COMMAND_FINISHED = 2,
    DISK_MODE_TWO_BLOCKS = 2,
    DISK_MODE_SECTORS = 3,
    DISK_BLOCK_SECTORS = 85,
    DISK_LAST_READ_SECTOR = 87,
    DISK_CORRECTION_LAG = 17,
    DISK_CORRECTION_SECTORS = 4,
    DISK_BAD_SECTOR_LIMIT = 4,
    BAD_SECTOR_ENTRY_SIZE = 4,

    DISK_CORRECTION_BUFFER = 0x05000000,
    DISK_SECTOR_BUFFER = 0x05000400,
    DISK_STATUS_ADDRESS = 0x05000508,
    DISK_CONTROL_ADDRESS = 0x05000510,
    DISK_STATUS_DATA_REQUEST = 0x40000000,
    DISK_STATUS_CORRECTION = 0x10000000,
    DISK_STATUS_BUFFER_ERROR = 0x08000000,
    DISK_STATUS_MECHANISM = 0x02000000,
    DISK_CONTROL_START = INT32_MIN,
    DISK_CONTROL_RESET = 0x10000000,
    DISK_CONTROL_ACKNOWLEDGE_MECHANISM = 0x01000000,
    DISK_CONTROL_MICRO_ERROR = 0x02000000,
    DISK_CONTROL_DOUBLE_ERROR = 0x00400000,
    DISK_CONTROL_SINGLE_ERROR = 0x00200000,

    TV_PAL = 0,
    TV_NTSC = 1,
    TV_MPAL = 2,
    VIDEO_CLOCK_PAL = 0x02F5B2D2,
    VIDEO_CLOCK_MPAL = 0x02E6025C,
    VIDEO_CLOCK_NTSC = 0x02E6D354,

    VIDEO_STATE_FLAGS = 0x00,
    VIDEO_STATE_RETRACES = 0x02,
    VIDEO_STATE_FRAMEBUFFER = 0x04,
    VIDEO_STATE_MODE = 0x08,
    VIDEO_STATE_CONTROL = 0x0C,
    VIDEO_STATE_QUEUE = 0x10,
    VIDEO_STATE_MESSAGE = 0x14,
    VIDEO_STATE_X_SCALE = 0x20,
    VIDEO_STATE_Y_FACTOR = 0x24,
    VIDEO_STATE_Y_OFFSET = 0x28,
    VIDEO_STATE_Y_SCALE = 0x2C,
    VIDEO_STATE_SIZE = 0x30,

    VIDEO_FLAG_MODE = 0x01,
    VIDEO_FLAG_X_SCALE = 0x02,
    VIDEO_FLAG_Y_FACTOR = 0x04,
    VIDEO_FLAG_CONTROL = 0x08,
    VIDEO_FLAG_FRAMEBUFFER = 0x10,
    VIDEO_FLAG_BLACK = 0x20,
    VIDEO_FLAG_REPEAT_LINE = 0x40,
    VIDEO_FLAG_FADE = 0x80,

    MODE_CONTROL = 0x04,
    MODE_WIDTH = 0x08,
    MODE_BURST = 0x0C,
    MODE_VERTICAL_SYNC = 0x10,
    MODE_HORIZONTAL_SYNC = 0x14,
    MODE_LEAP = 0x18,
    MODE_HORIZONTAL_START = 0x1C,
    MODE_X_SCALE = 0x20,
    MODE_FIELDS = 0x28,
    MODE_SIZE = 0x50,
    FIELD_ORIGIN = 0x00,
    FIELD_Y_SCALE = 0x04,
    FIELD_VERTICAL_START = 0x08,
    FIELD_VERTICAL_BURST = 0x0C,
    FIELD_INTERRUPT_LINE = 0x10,
    FIELD_SIZE = 0x14,

    TASK_TYPE = 0x00,
    TASK_FLAGS = 0x04,
    TASK_BOOT = 0x08,
    TASK_BOOT_SIZE = 0x0C,
    TASK_CODE = 0x10,
    TASK_CODE_SIZE = 0x14,
    TASK_CODE_DATA = 0x18,
    TASK_CODE_DATA_SIZE = 0x1C,
    TASK_DRAM_STACK = 0x20,
    TASK_DRAM_STACK_SIZE = 0x24,
    TASK_OUTPUT_BUFFER = 0x28,
    TASK_OUTPUT_BUFFER_SIZE = 0x2C,
    TASK_DATA = 0x30,
    TASK_DATA_SIZE = 0x34,
    TASK_YIELD_DATA = 0x38,
    TASK_YIELD_DATA_SIZE = 0x3C,
    TASK_SIZE = 0x40,
    TASK_GRAPHICS = 1,
    TASK_AUDIO = 2,
    TASK_YIELDED = 0x1,
    TASK_DP_WAIT = 0x2,
    TASK_LOADABLE = 0x4,

    SCHEDULER_RETRACE_MESSAGE = 0x00,
    SCHEDULER_RESET_MESSAGE = 0x20,
    SCHEDULER_EVENT_QUEUE = 0x40,
    SCHEDULER_EVENTS = 0x58,
    SCHEDULER_TASK_QUEUE = 0x78,
    SCHEDULER_TASK_MESSAGES = 0x90,
    SCHEDULER_THREAD = 0xB0,
    SCHEDULER_CLIENTS = 0x260,
    SCHEDULER_AUDIO_HEAD = 0x264,
    SCHEDULER_GRAPHICS_HEAD = 0x268,
    SCHEDULER_AUDIO_TAIL = 0x26C,
    SCHEDULER_GRAPHICS_TAIL = 0x270,
    SCHEDULER_RSP_TASK = 0x274,
    SCHEDULER_RDP_TASK = 0x278,
    SCHEDULER_RETRACES = 0x27C,
    SCHEDULER_AUDIO_WAITING = 0x280,

    MESSAGE_RETRACE = 1,
    MESSAGE_TASK_DONE = 2,
    MESSAGE_RESET = 4,
    MESSAGE_CONTROLLERS = 5,

    CLIENT_NEXT = 0x00,
    CLIENT_QUEUE = 0x04,

    RCP_TASK_NEXT = 0x00,
    RCP_TASK_STATE = 0x04,
    RCP_TASK_FLAGS = 0x08,
    RCP_TASK_FRAMEBUFFER = 0x0C,
    RCP_TASK_LIST = 0x10,
    RCP_TASK_REPLY_QUEUE = 0x50,
    RCP_TASK_REPLY_MESSAGE = 0x54,

    RCP_NEEDS_RDP = 0x01,
    RCP_NEEDS_RSP = 0x02,
    RCP_NEEDS_BOTH = RCP_NEEDS_RSP | RCP_NEEDS_RDP,
    RCP_STATE_YIELD = 0x10,
    RCP_STATE_YIELDED = 0x20,
    RCP_FLAG_LIST_IN_RDRAM = 0x04,
    RCP_FLAG_PARALLEL = 0x10,
    RCP_FLAG_LAST_TASK = 0x20,
    RCP_FLAG_SWAP_BUFFER = 0x40,
    RSP_FREE = 0x02,
    RDP_FREE = 0x01,
    RCP_TYPE_MASK = RCP_NEEDS_BOTH | RCP_FLAG_LIST_IN_RDRAM,
};

static inline gpr sdk_call(uint8_t* rdram, recomp_context* ctx, uint32_t function) {
    LOOKUP_FUNC(function)(rdram, ctx);
    return ctx->r2;
}

static inline gpr sdk_call_1(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr argument) {
    ctx->r4 = argument;
    return sdk_call(rdram, ctx, function);
}

static inline gpr sdk_call_2(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr first, gpr second) {
    ctx->r5 = second;
    return sdk_call_1(rdram, ctx, function, first);
}

static inline gpr sdk_call_3(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr first, gpr second,
                             gpr third) {
    ctx->r6 = third;
    return sdk_call_2(rdram, ctx, function, first, second);
}

static inline gpr disable_interrupts(uint8_t* rdram, recomp_context* ctx) {
    LOOKUP_FUNC(AERO_ENTRY(aero_disable_interrupts))(rdram, ctx);
    return ctx->r2;
}

static inline void restore_interrupts(uint8_t* rdram, recomp_context* ctx, gpr status) {
    ctx->r4 = status;
    LOOKUP_FUNC(AERO_ENTRY(aero_restore_interrupts))(rdram, ctx);
}

static inline void suspend_running_thread(uint8_t* rdram, recomp_context* ctx, gpr queue, int16_t state) {
    MEM_H(THREAD_STATE, GLOBAL_W(RUNNING_THREAD)) = state;
    sdk_call_1(rdram, ctx, AERO_ENTRY(aero_suspend_running_thread), queue);
}

static inline int32_t video_clock_for(int32_t tv_type) {
    return tv_type == TV_PAL ? VIDEO_CLOCK_PAL : tv_type == TV_MPAL ? VIDEO_CLOCK_MPAL : VIDEO_CLOCK_NTSC;
}

static inline gpr uncached_address(uint32_t address) {
    return (gpr)(int32_t)(address | (uint32_t)UNCACHED_SEGMENT);
}

static inline uint64_t sdk_wide_result(const recomp_context* ctx) {
    return (uint64_t)(uint32_t)ctx->r2 << 32 | (uint32_t)ctx->r3;
}

static inline uint64_t sdk_load_u64(uint8_t* rdram, gpr base, int32_t offset) {
    return (uint64_t)(uint32_t)MEM_W(offset, base) << 32 | (uint32_t)MEM_W(offset + U64_LOW, base);
}

static inline void sdk_store_u64(uint8_t* rdram, gpr base, int32_t offset, uint64_t value) {
    MEM_W(offset, base) = (int32_t)(value >> 32);
    MEM_W(offset + U64_LOW, base) = (int32_t)value;
}

static inline uint64_t microseconds_to_cycles(uint8_t* rdram, recomp_context* ctx, int32_t microseconds) {
    enum { MICROSECONDS_PER_SECOND = 1000000 };
    const uint64_t rate = sdk_load_u64(rdram, COUNTER_CLOCK_RATE, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_multiply_u64), 0, microseconds, S32(rate >> 32), S32(rate));
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_divide_u64), ctx->r2, ctx->r3, 0, MICROSECONDS_PER_SECOND);
    return sdk_wide_result(ctx);
}

typedef struct {
    gpr timer, queue, message;
} Delay;

static inline void wait_cycles(uint8_t* rdram, recomp_context* ctx, Delay delay, uint64_t cycles) {
    sdk_store_u64(rdram, ctx->r29, STACK_ARGUMENT(4), 0);
    MEM_W(STACK_ARGUMENT(6), ctx->r29) = (int32_t)delay.queue;
    MEM_W(STACK_ARGUMENT(7), ctx->r29) = (int32_t)delay.message;
    aero_guest_call(rdram, ctx, AERO_ENTRY(osSetTimer), delay.timer, ctx->r5, S32(cycles >> 32), S32(cycles));
}

static inline int32_t raise_priority(uint8_t* rdram, recomp_context* ctx, int32_t wanted) {
    const int32_t current = (int32_t)sdk_call_1(rdram, ctx, AERO_ENTRY(osGetThreadPri), 0);
    if (current >= wanted) return PRIORITY_UNCHANGED;
    sdk_call_2(rdram, ctx, AERO_ENTRY(osSetThreadPri), 0, wanted);
    return current;
}

static inline void return_to_priority(uint8_t* rdram, recomp_context* ctx, int32_t previous) {
    if (previous != PRIORITY_UNCHANGED) sdk_call_2(rdram, ctx, AERO_ENTRY(osSetThreadPri), 0, previous);
}

typedef struct {
    gpr thread, stack;
    uint32_t entry;
    gpr manager;
    int32_t priority;
} ManagerThread;

static inline void create_manager_thread(uint8_t* rdram, recomp_context* ctx, ManagerThread manager) {
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = (int32_t)ADD32(manager.stack, MANAGER_STACK_SIZE);
    MEM_W(STACK_ARGUMENT(5), ctx->r29) = manager.priority;
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateThread), manager.thread, 0, (gpr)(int32_t)manager.entry,
                    manager.manager);
}

#endif

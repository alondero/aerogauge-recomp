#include "sdk/sdk_kernel.h"

enum {
    IDLE_THREAD_ID = 1,
    IDLE_STACK_SIZE = 0x2000,
    MAIN_THREAD_ID = 6,
    MAIN_PRIORITY = 10,
    PI_PRIORITY = 150,
    PI_COMMAND_COUNT = 200,
    MAIN_MESSAGE_COUNT = 64,
    SCHEDULER_PRIORITY = 13,
    MAXIMUM_ARGUMENTS = 30,

    VIDEO_MODE_NTSC = 2,

    CLOCK_RETRACES = 0,
    CLOCK_STEP = 4,
    CLOCK_INTERVAL = 5,

    STEP_RUN_SCENE = 0,
    STEP_RENDER = 1,
    STEP_STOPPED = 2,
};

static int split_arguments(uint8_t* rdram, gpr command, gpr arguments[MAXIMUM_ARGUMENTS]) {
    enum { CHARACTER_SIZE = 1 };
    int count = 0;
    while (POINTEE_BU(command) != 0) {
        while (POINTEE_BU(command) == ' ') {
            POINTEE_B(command) = 0;
            command = ADD32(command, CHARACTER_SIZE);
        }
        if (POINTEE_BU(command) != 0 && count < MAXIMUM_ARGUMENTS) arguments[count++] = command;
        while (POINTEE_BU(command) != 0 && POINTEE_BU(command) != ' ') command = ADD32(command, CHARACTER_SIZE);
    }
    return count;
}

void aero_parse_boot_options(uint8_t* rdram, recomp_context* ctx) {
    enum { OPTION_LETTER = 1 };
    if (ctx->r4 == 0) return;
    gpr arguments[MAXIMUM_ARGUMENTS];
    const int count = split_arguments(rdram, ctx->r4, arguments);
    for (int i = 0; i < count && POINTEE_BU(arguments[i]) == '-'; ++i) {
        switch (MEM_BU(OPTION_LETTER, arguments[i])) {
            case 'd': GLOBAL_W(OPTION_D_HOLD_MAIN_THREAD) = 1; break;
            case 'g': GLOBAL_W(OPTION_G_UNREAD) = 1; break;
            case 'l': GLOBAL_W(OPTION_L_UNREAD) = 1; break;
            case 'n': GLOBAL_W(OPTION_N_UNREAD) = 1; break;
            case 's': GLOBAL_W(OPTION_S_UNREAD) = 1; break;
            case 'v': GLOBAL_W(OPTION_V_UNREAD) = 1; break;
            default: break;
        }
    }
}

void aero_start_program(uint8_t* rdram, recomp_context* ctx) {
    enum { DOUBLE_WORD = 8 };
    const uint32_t size = (uint32_t)SUB32(GHOST_BUFFERS, ZEROED_MEMORY);
    for (uint32_t offset = 0; offset < size; offset += DOUBLE_WORD) {
        const gpr words = ADD32(ZEROED_MEMORY, offset);
        POINTEE_W(words) = 0;
        MEM_W(U64_LOW, words) = 0;
    }
    ctx->r29 = BOOT_STACK_TOP;
    LOOKUP_FUNC(AERO_ENTRY(aero_boot))(rdram, ctx);
}

void aero_boot(uint8_t* rdram, recomp_context* ctx) {
    const gpr argument = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    LOOKUP_FUNC(AERO_ENTRY(__osInitialize_common))(rdram, ctx);
    ctx->r4 = 0;
    aero_parse_boot_options(rdram, ctx);
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = (int32_t)ADD32(IDLE_STACK, IDLE_STACK_SIZE);
    MEM_W(STACK_ARGUMENT(5), ctx->r29) = MAIN_PRIORITY;
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateThread), IDLE_THREAD, IDLE_THREAD_ID,
                    (gpr)(int32_t)AERO_ENTRY(aero_idle_thread), argument);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osStartThread), IDLE_THREAD, 0, 0, 0);
    ctx->r29 = caller_stack;
}

static void create_main_thread(uint8_t* rdram, recomp_context* ctx, int32_t priority) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = (int32_t)FRAME_QUEUE;
    MEM_W(STACK_ARGUMENT(5), ctx->r29) = priority;
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateThread), MAIN_THREAD, MAIN_THREAD_ID,
                    (gpr)(int32_t)AERO_ENTRY(aero_main_thread), 0);
    ctx->r29 = caller_stack;
}

static void start_main_thread(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osStartThread), MAIN_THREAD, 0, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_create_main_thread(uint8_t* rdram, recomp_context* ctx) { create_main_thread(rdram, ctx, (int32_t)ctx->r4); }
void aero_start_main_thread(uint8_t* rdram, recomp_context* ctx) { start_main_thread(rdram, ctx); }

void aero_idle_thread(uint8_t* rdram, recomp_context* ctx) {
    aero_guest_enter(ctx, 0x18);
    create_main_thread(rdram, ctx, MAIN_PRIORITY);
    if (GLOBAL_W(OPTION_D_HOLD_MAIN_THREAD) == 0) start_main_thread(rdram, ctx);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osSetThreadPri), 0, 0, 0, 0);
    for (;;) pause_self(rdram);
}

static void init_cartridge_access(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_BU(PI_UNINITIALIZED) == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreatePiManager), PI_PRIORITY, PI_COMMAND_QUEUE, PI_COMMANDS,
                    PI_COMMAND_COUNT);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), BOOT_DMA_QUEUE, BOOT_DMA_MESSAGES, 1, 0);
    GLOBAL_B(PI_UNINITIALIZED) = 0;
    ctx->r29 = caller_stack;
}

void aero_init_cartridge_access(uint8_t* rdram, recomp_context* ctx) { init_cartridge_access(rdram, ctx); }

static void read_cartridge(uint8_t* rdram, recomp_context* ctx, gpr source, gpr destination, gpr size) {
    enum { FRAME = 0x48, MESSAGE = 0x2C, REQUEST = 0x30 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osInvalDCache), destination, size, 0, 0);
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = (int32_t)destination;
    MEM_W(STACK_ARGUMENT(5), ctx->r29) = (int32_t)size;
    MEM_W(STACK_ARGUMENT(6), ctx->r29) = (int32_t)BOOT_DMA_QUEUE;
    aero_guest_call(rdram, ctx, AERO_ENTRY(osPiStartDma), ADD32(ctx->r29, REQUEST), 0, 0, source);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osRecvMesg), BOOT_DMA_QUEUE, ADD32(ctx->r29, MESSAGE), OS_MESG_BLOCK, 0);
    ctx->r29 = caller_stack;
}

void aero_read_cartridge(uint8_t* rdram, recomp_context* ctx) {
    read_cartridge(rdram, ctx, ctx->r4, ctx->r5, ctx->r6);
}

void aero_read_cartridge_range(uint8_t* rdram, recomp_context* ctx) {
    enum { RANGE_START = 0, RANGE_END = 4 };
    const gpr start = MEM_W(RANGE_START, ctx->r5);
    read_cartridge(rdram, ctx, start, ctx->r4, SUB32(MEM_W(RANGE_END, ctx->r5), start));
}

static void init_systems(uint8_t* rdram, recomp_context* ctx) {
    enum { RETRACES_PER_MESSAGE = 1, LOW_BYTE = 3 };
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    if (!aero_japan) LOOKUP_FUNC(AERO_ENTRY_US(aero_select_video_mode))(rdram, ctx);
    init_cartridge_access(rdram, ctx);
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = RETRACES_PER_MESSAGE;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_create_scheduler), SCHEDULER, SCHEDULER_QUEUE, SCHEDULER_PRIORITY,
                    aero_japan ? VIDEO_MODE_NTSC : MEM_BU(LOW_BYTE, SELECTED_VIDEO_MODE));
    GLOBAL_W(SCHEDULER_QUEUE) =
        (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_get_scheduler_queue), SCHEDULER, 0, 0, 0);
    LOOKUP_FUNC(AERO_ENTRY(aero_init_audio))(rdram, ctx);
    LOOKUP_FUNC(AERO_ENTRY(aero_init_sequence_slots))(rdram, ctx);
    LOOKUP_FUNC(AERO_ENTRY(aero_init_effect_slots))(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_init_systems(uint8_t* rdram, recomp_context* ctx) { init_systems(rdram, ctx); }

static int run_retrace(uint8_t* rdram, recomp_context* ctx) {
    const int32_t step = MEM_BU(CLOCK_STEP, FRAME_CLOCK);
    if (step == STEP_RUN_SCENE) {
        LOOKUP_FUNC(AERO_ENTRY(aero_run_scene_frame))(rdram, ctx);
        return 1;
    }
    if (step != STEP_RENDER) return 0;
    LOOKUP_FUNC(AERO_ENTRY(aero_render_game_frame))(rdram, ctx);
    LOOKUP_FUNC(AERO_ENTRY(aero_connected_ports))(rdram, ctx);
    if (ctx->r2 != 0 && GLOBAL_W(PADS_PENDING) == 0) {
        GLOBAL_W(PADS_PENDING) = 1;
        aero_guest_call(rdram, ctx, AERO_ENTRY(osContStartReadData), FRAME_QUEUE, 0, 0, 0);
    }
    return 1;
}

static void advance_clock(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t next = (uint8_t)(MEM_BU(CLOCK_STEP, FRAME_CLOCK) + 1);
    const uint8_t interval = MEM_BU(CLOCK_INTERVAL, FRAME_CLOCK);
    MEM_B(CLOCK_STEP, FRAME_CLOCK) = next;
    if (interval == 0) do_break(FRAME_INTERVAL_ZERO_TRAP);
    MEM_B(CLOCK_STEP, FRAME_CLOCK) = next % interval;
    MEM_W(CLOCK_RETRACES, FRAME_CLOCK) = (int32_t)((uint32_t)MEM_W(CLOCK_RETRACES, FRAME_CLOCK) + 1);
    LOOKUP_FUNC(AERO_ENTRY(aero_update_audio_players))(rdram, ctx);
}

static void run_main_loop(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x50, MESSAGE = 0x4C };
    aero_guest_enter(ctx, FRAME);
    const gpr message = ADD32(ctx->r29, MESSAGE);
    POINTEE_W(message) = 0;
    for (;;) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(osRecvMesg), FRAME_QUEUE, message, OS_MESG_BLOCK, 0);
        switch (POINTEE_H(POINTEE_W(message))) {
            case MESSAGE_RETRACE:
                if (run_retrace(rdram, ctx)) advance_clock(rdram, ctx);
                break;
            case MESSAGE_TASK_DONE:
                GLOBAL_W(FRAMES_IN_FLIGHT) = (int32_t)((uint32_t)GLOBAL_W(FRAMES_IN_FLIGHT) - 1);
                break;
            case MESSAGE_RESET:
                MEM_B(CLOCK_STEP, FRAME_CLOCK) = STEP_STOPPED;
                GLOBAL_W(FRAMES_IN_FLIGHT) = (int32_t)((uint32_t)GLOBAL_W(FRAMES_IN_FLIGHT) + 2);
                aero_guest_call(rdram, ctx, AERO_ENTRY(osViBlack), 1, 0, 0, 0);
                GLOBAL_W(PADS_PENDING) = 1;
                MEM_W(CLOCK_RETRACES, FRAME_CLOCK) = 0;
                break;
            case MESSAGE_CONTROLLERS:
                LOOKUP_FUNC(AERO_ENTRY(aero_read_controllers))(rdram, ctx);
                GLOBAL_W(PADS_PENDING) = 0;
                break;
            default: break;
        }
    }
}

void aero_main_loop(uint8_t* rdram, recomp_context* ctx) { run_main_loop(rdram, ctx); }

void aero_main_thread(uint8_t* rdram, recomp_context* ctx) {
    aero_guest_enter(ctx, 0x20);
    init_systems(rdram, ctx);
    LOOKUP_FUNC(AERO_ENTRY(aero_reset_scene_state))(rdram, ctx);
    MEM_W(CLOCK_RETRACES, FRAME_CLOCK) = 0;
    MEM_B(CLOCK_STEP, FRAME_CLOCK) = STEP_RUN_SCENE;
    MEM_B(CLOCK_INTERVAL, FRAME_CLOCK) = 2;
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), FRAME_QUEUE, MAIN_MESSAGES, MAIN_MESSAGE_COUNT, 0);
    const gpr start_held = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_init_controllers), FRAME_QUEUE, 0, 0, 0);
    GLOBAL_W(SCENE_REQUESTED) = start_held != 0 ? SCENE_PAK_MENU : SCENE_BOOT;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_add_scheduler_client), SCHEDULER, SCHEDULER_CLIENT, FRAME_QUEUE, 0);
    while (aero_guest_result(rdram, ctx, AERO_ENTRY(osRecvMesg), FRAME_QUEUE, 0, OS_MESG_NOBLOCK, 0) == 0) continue;
    run_main_loop(rdram, ctx);
}

void aero_select_video_mode(uint8_t* rdram, recomp_context* ctx) {
    enum { VIDEO_MODE_MPAL = 30 };
    (void)ctx;
    GLOBAL_W(SELECTED_VIDEO_MODE) = GLOBAL_W(TV_TYPE) == TV_MPAL ? VIDEO_MODE_MPAL : VIDEO_MODE_NTSC;
}

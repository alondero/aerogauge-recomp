#include "aero_guest_sdk.h"

#define SDK_OS_INITIALIZE   AERO_ADDR(0x80070290u, 0x8006D640u)
#define SCHEDULER_CREATE    AERO_ADDR(0x80064A10u, 0x80065370u)
#define SCHEDULER_ADD       AERO_ADDR(0x80064B3Cu, 0x8006549Cu)
#define SCHEDULER_QUEUE     AERO_ADDR(0x80064C14u, 0x80065580u)
#define INIT_GRAPHICS       AERO_ADDR(0x80000450u, 0x80000450u)
#define INIT_AUDIO          AERO_ADDR(0x80000638u, 0x80000634u)
#define INIT_AUDIO_PLAYERS  AERO_ADDR(0x8000144Cu, 0x8000152Cu)
#define UPDATE_AUDIO        AERO_ADDR(0x80004A34u, 0x80004C74u)
#define INIT_SCENES         AERO_ADDR(0x80015C40u, 0x800165B0u)
#define RUN_SCENE_FRAME     AERO_ADDR(0x80015C8Cu, 0x800165FCu)
#define RENDER_GAME_FRAME   AERO_ADDR(0x8001E540u, 0x8001EDC0u)
#define CONNECTED_PORTS     AERO_ADDR(0x800093DCu, 0x8000994Cu)
#define INIT_CONTROLLERS    AERO_ADDR(0x80009150u, 0x800096C0u)
#define READ_CONTROLLERS    AERO_ADDR(0x800092C4u, 0x8000982Cu)
#define USA_SELECT_VIDEO_MODE 0x80065AD0u
#define IDLE_ENTRY          AERO_ADDR(0x80065454u, 0x80065E14u)
#define MAIN_ENTRY          AERO_ADDR(0x800657B0u, 0x80066270u)

#define BOOT_ENTRY          AERO_ADDR(0x800653F0u, 0x80065DB0u)

#define ZEROED_MEMORY       AERO_GUEST(0x800C7CD0u, 0x800C4DC0u)
#define BOOT_STACK_TOP      AERO_GUEST(0x801A2090u, 0x8019F090u)
#define IDLE_THREAD         AERO_GUEST(0x801A2090u, 0x8019F090u)
#define IDLE_STACK_TOP      AERO_GUEST(0x801A4240u, 0x801A1240u)
#define PI_COMMANDS         AERO_GUEST(0x801A4240u, 0x801A1260u)
#define PI_COMMAND_QUEUE    AERO_GUEST(0x801A4560u, 0x801A1580u)
#define DMA_MESSAGES        AERO_GUEST(0x801A4578u, 0x801A1598u)
#define DMA_QUEUE           AERO_GUEST(0x801A4580u, 0x801A15A0u)
#define MAIN_THREAD         AERO_GUEST(0x801A45A0u, 0x801A15C0u)
#define MAIN_QUEUE          AERO_GUEST(0x801A8750u, 0x801A5770u)
#define MAIN_MESSAGES       AERO_GUEST(0x801A8768u, 0x801A5788u)
#define SCHEDULER           AERO_GUEST(0x801A8868u, 0x801A5888u)
#define SCHEDULER_COMMANDS  AERO_GUEST(0x801AAAF0u, 0x801A7B10u)
#define SCHEDULER_CLIENT    AERO_GUEST(0x801AAAF8u, 0x801A7B18u)
#define FRAME_CLOCK         AERO_GUEST(0x801AAB00u, 0x801A7B20u)
#define GRAPHICS_TASKS      AERO_GUEST(0x8008B850u, 0x8008B3F0u)
#define VIDEO_MODE          AERO_GUEST(0x80092E3Cu, 0x80090DA8u)
#define PADS_PENDING        AERO_GUEST(0x80092E20u, 0x80090D8Cu)
#define PI_UNINITIALIZED    AERO_GUEST(0x80092E10u, 0x80090D70u)
#define GAME_MODE           AERO_GUEST(0x8013FF84u, 0x8013D004u)
#define OPTION_V            AERO_GUEST(0x80092DF0u, 0x80090D50u)
#define OPTION_D            AERO_GUEST(0x80092DF4u, 0x80090D54u)
#define OPTION_S            AERO_GUEST(0x80092DF8u, 0x80090D58u)
#define OPTION_L            AERO_GUEST(0x80092DFCu, 0x80090D5Cu)
#define OPTION_N            AERO_GUEST(0x80092E00u, 0x80090D60u)
#define OPTION_G            AERO_GUEST(0x80092E04u, 0x80090D64u)

enum {
    IDLE_THREAD_ID = 1,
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

    MODE_TITLE = 0,
    MODE_START_HELD = 7,

    MESSAGE_RETRACE = 1,
    MESSAGE_TASK_DONE = 2,
    MESSAGE_RESET = 4,
    MESSAGE_CONTROLLERS = 5,
};

static int split_arguments(uint8_t* rdram, gpr command, gpr arguments[MAXIMUM_ARGUMENTS]) {
    int count = 0;
    while (MEM_BU(0, command) != 0) {
        while (MEM_BU(0, command) == ' ') {
            MEM_B(0, command) = 0;
            command = ADD32(command, 1);
        }
        if (MEM_BU(0, command) != 0 && count < MAXIMUM_ARGUMENTS) arguments[count++] = command;
        while (MEM_BU(0, command) != 0 && MEM_BU(0, command) != ' ') command = ADD32(command, 1);
    }
    return count;
}

void aero_parse_boot_options(uint8_t* rdram, recomp_context* ctx) {
    if (ctx->r4 == 0) return;
    gpr arguments[MAXIMUM_ARGUMENTS];
    const int count = split_arguments(rdram, ctx->r4, arguments);
    for (int i = 0; i < count && MEM_BU(0, arguments[i]) == '-'; ++i) {
        switch (MEM_BU(1, arguments[i])) {
            case 'd': MEM_W(0, OPTION_D) = 1; break;
            case 'g': MEM_W(0, OPTION_G) = 1; break;
            case 'l': MEM_W(0, OPTION_L) = 1; break;
            case 'n': MEM_W(0, OPTION_N) = 1; break;
            case 's': MEM_W(0, OPTION_S) = 1; break;
            case 'v': MEM_W(0, OPTION_V) = 1; break;
            default: break;
        }
    }
}

void aero_start_program(uint8_t* rdram, recomp_context* ctx) {
    enum { DOUBLE_WORD = 8 };
    const uint32_t size = AERO_ADDR(0xE81A0u, 0xE8050u);
    for (uint32_t offset = 0; offset < size; offset += DOUBLE_WORD) {
        const gpr words = ADD32(ZEROED_MEMORY, offset);
        MEM_W(0, words) = 0;
        MEM_W(4, words) = 0;
    }
    ctx->r29 = BOOT_STACK_TOP;
    LOOKUP_FUNC(BOOT_ENTRY)(rdram, ctx);
}

void aero_boot(uint8_t* rdram, recomp_context* ctx) {
    const gpr argument = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    LOOKUP_FUNC(SDK_OS_INITIALIZE)(rdram, ctx);
    ctx->r4 = 0;
    aero_parse_boot_options(rdram, ctx);
    MEM_W(0x10, ctx->r29) = (int32_t)IDLE_STACK_TOP;
    MEM_W(0x14, ctx->r29) = MAIN_PRIORITY;
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_THREAD, IDLE_THREAD, IDLE_THREAD_ID, (gpr)(int32_t)IDLE_ENTRY, argument);
    aero_guest_call(rdram, ctx, SDK_OS_START_THREAD, IDLE_THREAD, 0, 0, 0);
    ctx->r29 = caller_stack;
}

static void create_main_thread(uint8_t* rdram, recomp_context* ctx, int32_t priority) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    MEM_W(0x10, ctx->r29) = (int32_t)MAIN_QUEUE;
    MEM_W(0x14, ctx->r29) = priority;
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_THREAD, MAIN_THREAD, MAIN_THREAD_ID, (gpr)(int32_t)MAIN_ENTRY, 0);
    ctx->r29 = caller_stack;
}

static void start_main_thread(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_guest_call(rdram, ctx, SDK_OS_START_THREAD, MAIN_THREAD, 0, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_create_main_thread(uint8_t* rdram, recomp_context* ctx) { create_main_thread(rdram, ctx, (int32_t)ctx->r4); }
void aero_start_main_thread(uint8_t* rdram, recomp_context* ctx) { start_main_thread(rdram, ctx); }

void aero_idle_thread(uint8_t* rdram, recomp_context* ctx) {
    aero_guest_enter(ctx, 0x18);
    create_main_thread(rdram, ctx, MAIN_PRIORITY);
    if (MEM_W(0, OPTION_D) == 0) start_main_thread(rdram, ctx);
    aero_guest_call(rdram, ctx, SDK_OS_SET_THREAD_PRI, 0, 0, 0, 0);
    for (;;) pause_self(rdram);
}

static void init_cartridge_access(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_BU(0, PI_UNINITIALIZED) == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_PI_MANAGER, PI_PRIORITY, PI_COMMAND_QUEUE, PI_COMMANDS, PI_COMMAND_COUNT);
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, DMA_QUEUE, DMA_MESSAGES, 1, 0);
    MEM_B(0, PI_UNINITIALIZED) = 0;
    ctx->r29 = caller_stack;
}

void aero_init_cartridge_access(uint8_t* rdram, recomp_context* ctx) { init_cartridge_access(rdram, ctx); }

static void read_cartridge(uint8_t* rdram, recomp_context* ctx, gpr source, gpr destination, gpr size) {
    enum { FRAME = 0x48, MESSAGE = 0x2C, REQUEST = 0x30 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, SDK_OS_INVAL_D_CACHE, destination, size, 0, 0);
    MEM_W(0x10, ctx->r29) = (int32_t)destination;
    MEM_W(0x14, ctx->r29) = (int32_t)size;
    MEM_W(0x18, ctx->r29) = (int32_t)DMA_QUEUE;
    aero_guest_call(rdram, ctx, SDK_OS_PI_START_DMA, ADD32(ctx->r29, REQUEST), 0, 0, source);
    aero_guest_call(rdram, ctx, SDK_OS_RECV_MESG, DMA_QUEUE, ADD32(ctx->r29, MESSAGE), OS_MESG_BLOCK, 0);
    ctx->r29 = caller_stack;
}

void aero_read_cartridge(uint8_t* rdram, recomp_context* ctx) {
    read_cartridge(rdram, ctx, ctx->r4, ctx->r5, ctx->r6);
}

void aero_read_cartridge_range(uint8_t* rdram, recomp_context* ctx) {
    const gpr start = MEM_W(0, ctx->r5);
    read_cartridge(rdram, ctx, start, ctx->r4, SUB32(MEM_W(4, ctx->r5), start));
}

static void init_systems(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    if (!aero_japan) LOOKUP_FUNC(USA_SELECT_VIDEO_MODE)(rdram, ctx);
    init_cartridge_access(rdram, ctx);
    MEM_W(0x10, ctx->r29) = 1;
    aero_guest_call(rdram, ctx, SCHEDULER_CREATE, SCHEDULER, SCHEDULER_COMMANDS, SCHEDULER_PRIORITY,
                    aero_japan ? VIDEO_MODE_NTSC : MEM_BU(3, VIDEO_MODE));
    MEM_W(0, SCHEDULER_COMMANDS) = (int32_t)aero_guest_result(rdram, ctx, SCHEDULER_QUEUE, SCHEDULER, 0, 0, 0);
    LOOKUP_FUNC(INIT_GRAPHICS)(rdram, ctx);
    LOOKUP_FUNC(INIT_AUDIO)(rdram, ctx);
    LOOKUP_FUNC(INIT_AUDIO_PLAYERS)(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_init_systems(uint8_t* rdram, recomp_context* ctx) { init_systems(rdram, ctx); }

static int run_retrace(uint8_t* rdram, recomp_context* ctx) {
    const int32_t step = MEM_BU(CLOCK_STEP, FRAME_CLOCK);
    if (step == 0) {
        LOOKUP_FUNC(RUN_SCENE_FRAME)(rdram, ctx);
        return 1;
    }
    if (step != 1) return 0;
    LOOKUP_FUNC(RENDER_GAME_FRAME)(rdram, ctx);
    LOOKUP_FUNC(CONNECTED_PORTS)(rdram, ctx);
    if (ctx->r2 != 0 && MEM_W(0, PADS_PENDING) == 0) {
        MEM_W(0, PADS_PENDING) = 1;
        aero_guest_call(rdram, ctx, SDK_OS_CONT_START_READ_DATA, MAIN_QUEUE, 0, 0, 0);
    }
    return 1;
}

static void advance_clock(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t next = (uint8_t)(MEM_BU(CLOCK_STEP, FRAME_CLOCK) + 1);
    const uint8_t interval = MEM_BU(CLOCK_INTERVAL, FRAME_CLOCK);
    MEM_B(CLOCK_STEP, FRAME_CLOCK) = next;
    if (interval == 0) do_break(AERO_ADDR(0x80065A20u, 0x800664D4u));
    MEM_B(CLOCK_STEP, FRAME_CLOCK) = next % interval;
    MEM_W(CLOCK_RETRACES, FRAME_CLOCK) = (int32_t)((uint32_t)MEM_W(CLOCK_RETRACES, FRAME_CLOCK) + 1);
    LOOKUP_FUNC(UPDATE_AUDIO)(rdram, ctx);
}

static void run_main_loop(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x50, MESSAGE = 0x4C };
    aero_guest_enter(ctx, FRAME);
    const gpr message = ADD32(ctx->r29, MESSAGE);
    MEM_W(0, message) = 0;
    for (;;) {
        aero_guest_call(rdram, ctx, SDK_OS_RECV_MESG, MAIN_QUEUE, message, OS_MESG_BLOCK, 0);
        switch (MEM_H(0, MEM_W(0, message))) {
            case MESSAGE_RETRACE:
                if (run_retrace(rdram, ctx)) advance_clock(rdram, ctx);
                break;
            case MESSAGE_TASK_DONE:
                MEM_W(0, GRAPHICS_TASKS) = (int32_t)((uint32_t)MEM_W(0, GRAPHICS_TASKS) - 1);
                break;
            case MESSAGE_RESET:
                MEM_B(CLOCK_STEP, FRAME_CLOCK) = 2;
                MEM_W(0, GRAPHICS_TASKS) = (int32_t)((uint32_t)MEM_W(0, GRAPHICS_TASKS) + 2);
                aero_guest_call(rdram, ctx, SDK_OS_VI_BLACK, 1, 0, 0, 0);
                MEM_W(0, PADS_PENDING) = 1;
                MEM_W(CLOCK_RETRACES, FRAME_CLOCK) = 0;
                break;
            case MESSAGE_CONTROLLERS:
                LOOKUP_FUNC(READ_CONTROLLERS)(rdram, ctx);
                MEM_W(0, PADS_PENDING) = 0;
                break;
            default: break;
        }
    }
}

void aero_main_loop(uint8_t* rdram, recomp_context* ctx) { run_main_loop(rdram, ctx); }

void aero_main_thread(uint8_t* rdram, recomp_context* ctx) {
    aero_guest_enter(ctx, 0x20);
    init_systems(rdram, ctx);
    LOOKUP_FUNC(INIT_SCENES)(rdram, ctx);
    MEM_W(CLOCK_RETRACES, FRAME_CLOCK) = 0;
    MEM_B(CLOCK_STEP, FRAME_CLOCK) = 0;
    MEM_B(CLOCK_INTERVAL, FRAME_CLOCK) = 2;
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, MAIN_QUEUE, MAIN_MESSAGES, MAIN_MESSAGE_COUNT, 0);
    const gpr start_held = aero_guest_result(rdram, ctx, INIT_CONTROLLERS, MAIN_QUEUE, 0, 0, 0);
    MEM_W(0, GAME_MODE) = start_held != 0 ? MODE_START_HELD : MODE_TITLE;
    aero_guest_call(rdram, ctx, SCHEDULER_ADD, SCHEDULER, SCHEDULER_CLIENT, MAIN_QUEUE, 0);
    while (aero_guest_result(rdram, ctx, SDK_OS_RECV_MESG, MAIN_QUEUE, 0, OS_MESG_NOBLOCK, 0) == 0) continue;
    run_main_loop(rdram, ctx);
}

void aero_select_video_mode(uint8_t* rdram, recomp_context* ctx) {
    enum { TV_MPAL = 2, VIDEO_MODE_MPAL = 30 };
    (void)ctx;
    MEM_W(0, VIDEO_MODE) = MEM_W(0, (gpr)(int32_t)0x80000300u) == TV_MPAL ? VIDEO_MODE_MPAL : VIDEO_MODE_NTSC;
}

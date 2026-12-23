#include "sdk_kernel.h"

#define SHOWN_FRAME       AERO_GUEST(0x80094C50u, 0x800923E0u)
#define NEXT_FRAME        AERO_GUEST(0x80094C54u, 0x800923E4u)
#define VIDEO_MANAGER     AERO_GUEST(0x80093680u, 0x800915E0u)
#define RETRACE_COUNT     AERO_GUEST(0x8009369Cu, 0x8009369Cu)
#define VIDEO_THREAD      AERO_GUEST(0x801AAEB0u, 0x801A7CA0u)
#define VIDEO_STACK       AERO_GUEST(0x801AB060u, 0x801A7E50u)
#define VIDEO_QUEUE       AERO_GUEST(0x801AC060u, 0x801A8E50u)
#define VIDEO_MESSAGES    AERO_GUEST(0x801AC078u, 0x801A8E68u)
#define RETRACE_MESSAGE   AERO_GUEST(0x801AC090u, 0x801A8E80u)
#define COUNTER_MESSAGE   AERO_GUEST(0x801AC0A8u, 0x801A8E98u)
#define RUN_VIDEO_MANAGER AERO_ADDR(0x8006F980u, 0x8006FE78u)
#define INIT_TIMER_LIST   AERO_ADDR(0x80076D20u, 0x80077BE0u)
#define INIT_VIDEO_STATE  AERO_ADDR(0x80077120u, 0x80071410u)

enum {
    VIDEO_STATE = 0x00,
    VIDEO_RETRACES = 0x02,
    VIDEO_FRAMEBUFFER = 0x04,
    VIDEO_MODE = 0x08,
    VIDEO_CONTROL = 0x0C,
    VIDEO_QUEUE_POINTER = 0x10,
    VIDEO_QUEUE_MESSAGE = 0x14,
    MODE_CONTROL = 0x04,

    STATE_MODE = 0x01,
    STATE_FEATURES = 0x08,
    STATE_FRAMEBUFFER = 0x10,
    STATE_BLACK = 0x20,

    CONTROL_GAMMA_DITHER = 0x4,
    CONTROL_GAMMA = 0x8,
    CONTROL_DIVOT = 0x10,
    CONTROL_ANTIALIAS = 0x300,
    CONTROL_DITHER_FILTER = 0x10000,

    FEATURE_DITHER_FILTER_ON = 0x40,
    FEATURE_DITHER_FILTER_OFF = 0x80,
};

static gpr next_frame(uint8_t* rdram) { return MEM_W(0, NEXT_FRAME); }

static void add_state(uint8_t* rdram, uint16_t state) {
    const gpr frame = next_frame(rdram);
    MEM_H(VIDEO_STATE, frame) = (int16_t)(MEM_HU(VIDEO_STATE, frame) | state);
}

static void change_control(uint8_t* rdram, int32_t cleared, int32_t added) {
    const gpr frame = next_frame(rdram);
    MEM_W(VIDEO_CONTROL, frame) = (MEM_W(VIDEO_CONTROL, frame) & ~cleared) | added;
}

static void restore_mode_antialiasing(uint8_t* rdram) {
    const gpr frame = next_frame(rdram);
    const int32_t mode_control = MEM_W(MODE_CONTROL, MEM_W(VIDEO_MODE, frame));
    MEM_W(VIDEO_CONTROL, frame) = MEM_W(VIDEO_CONTROL, frame) | (mode_control & CONTROL_ANTIALIAS);
}

void sdk_osViSetSpecialFeatures(uint8_t* rdram, recomp_context* ctx) {
    static const struct { int32_t on, off, control; } k_switches[] = {
        {0x01, 0x02, CONTROL_GAMMA}, {0x04, 0x08, CONTROL_GAMMA_DITHER}, {0x10, 0x20, CONTROL_DIVOT}};
    const uint32_t features = (uint32_t)ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    for (size_t i = 0; i < sizeof(k_switches) / sizeof(k_switches[0]); ++i) {
        if (features & k_switches[i].on) change_control(rdram, 0, k_switches[i].control);
        if (features & k_switches[i].off) change_control(rdram, k_switches[i].control, 0);
    }
    if (features & FEATURE_DITHER_FILTER_ON) {
        change_control(rdram, 0, CONTROL_DITHER_FILTER);
        change_control(rdram, CONTROL_ANTIALIAS, 0);
    }
    if (features & FEATURE_DITHER_FILTER_OFF) {
        change_control(rdram, CONTROL_DITHER_FILTER, 0);
        restore_mode_antialiasing(rdram);
    }
    add_state(rdram, STATE_FEATURES);
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void sdk_osViBlack(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t black = (uint8_t)ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    const gpr frame = next_frame(rdram);
    const uint16_t state = MEM_HU(VIDEO_STATE, frame);
    MEM_H(VIDEO_STATE, frame) = (int16_t)(black ? state | STATE_BLACK : state & ~STATE_BLACK);
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void sdk_osViSetMode(uint8_t* rdram, recomp_context* ctx) {
    const int32_t mode = (int32_t)ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(VIDEO_MODE, next_frame(rdram)) = mode;
    MEM_H(VIDEO_STATE, next_frame(rdram)) = STATE_MODE;
    const gpr frame = next_frame(rdram);
    MEM_W(VIDEO_CONTROL, frame) = MEM_W(MODE_CONTROL, MEM_W(VIDEO_MODE, frame));
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void sdk_osViSetEvent(uint8_t* rdram, recomp_context* ctx) {
    const int32_t queue = (int32_t)ctx->r4;
    const int32_t message = (int32_t)ctx->r5;
    const int16_t retraces = (int16_t)ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(VIDEO_QUEUE_POINTER, next_frame(rdram)) = queue;
    MEM_W(VIDEO_QUEUE_MESSAGE, next_frame(rdram)) = message;
    MEM_H(VIDEO_RETRACES, next_frame(rdram)) = retraces;
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

static void read_framebuffer(uint8_t* rdram, recomp_context* ctx, gpr frame) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    const gpr framebuffer = MEM_W(VIDEO_FRAMEBUFFER, MEM_W(0, frame));
    restore_interrupts(rdram, ctx, status);
    ctx->r2 = framebuffer;
    ctx->r29 = caller_stack;
}

void sdk_osViGetCurrentFramebuffer(uint8_t* rdram, recomp_context* ctx) { read_framebuffer(rdram, ctx, SHOWN_FRAME); }
void sdk_osViGetNextFramebuffer(uint8_t* rdram, recomp_context* ctx) { read_framebuffer(rdram, ctx, NEXT_FRAME); }

void sdk_osViSwapBuffer(uint8_t* rdram, recomp_context* ctx) {
    const int32_t framebuffer = (int32_t)ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(VIDEO_FRAMEBUFFER, next_frame(rdram)) = framebuffer;
    add_state(rdram, STATE_FRAMEBUFFER);
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

static void write_manager_message(uint8_t* rdram, gpr message, int16_t type) {
    enum { MESSAGE_TYPE = 0, MESSAGE_PRIORITY = 2, MESSAGE_RETURN_QUEUE = 4 };
    MEM_H(MESSAGE_TYPE, message) = type;
    MEM_B(MESSAGE_PRIORITY, message) = 0;
    MEM_W(MESSAGE_RETURN_QUEUE, message) = 0;
}

void sdk_osCreateViManager(uint8_t* rdram, recomp_context* ctx) {
    enum { QUEUE_LENGTH = 5, EVENT_COUNTER = 3, EVENT_VIDEO = 7, TYPE_RETRACE = 0xD, TYPE_COUNTER = 0xE };
    const gpr manager = VIDEO_MANAGER;
    const int32_t priority = (int32_t)ctx->r4;
    if (MEM_W(MANAGER_ACTIVE, manager) != 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    sdk_call(rdram, ctx, INIT_TIMER_LIST);
    if (!aero_japan) MEM_W(0, RETRACE_COUNT) = 0;
    sdk_call_3(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, VIDEO_QUEUE, VIDEO_MESSAGES, QUEUE_LENGTH);
    write_manager_message(rdram, RETRACE_MESSAGE, TYPE_RETRACE);
    write_manager_message(rdram, COUNTER_MESSAGE, TYPE_COUNTER);
    sdk_call_3(rdram, ctx, SDK_OS_SET_EVENT_MESG, EVENT_VIDEO, VIDEO_QUEUE, RETRACE_MESSAGE);
    sdk_call_3(rdram, ctx, SDK_OS_SET_EVENT_MESG, EVENT_COUNTER, VIDEO_QUEUE, COUNTER_MESSAGE);
    const int32_t previous = raise_priority(rdram, ctx, priority);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(MANAGER_ACTIVE, manager) = 1;
    MEM_W(MANAGER_THREAD, manager) = (int32_t)VIDEO_THREAD;
    MEM_W(MANAGER_COMMAND_QUEUE, manager) = (int32_t)VIDEO_QUEUE;
    MEM_W(MANAGER_EVENT_QUEUE, manager) = (int32_t)VIDEO_QUEUE;
    MEM_W(MANAGER_ACCESS_QUEUE, manager) = 0;
    MEM_W(MANAGER_DMA, manager) = 0;
    MEM_W(MANAGER_DEVICE_DMA, manager) = 0;
    create_manager_thread(rdram, ctx,
                          (ManagerThread){VIDEO_THREAD, VIDEO_STACK, RUN_VIDEO_MANAGER, manager, priority});
    sdk_call(rdram, ctx, INIT_VIDEO_STATE);
    sdk_call_1(rdram, ctx, SDK_OS_START_THREAD, VIDEO_THREAD);
    restore_interrupts(rdram, ctx, status);
    return_to_priority(rdram, ctx, previous);
    ctx->r29 = caller_stack;
}

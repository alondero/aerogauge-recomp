#include "sdk_kernel.h"

enum {
    CONTROL_GAMMA_DITHER = 0x4,
    CONTROL_GAMMA = 0x8,
    CONTROL_DIVOT = 0x10,
    CONTROL_ANTIALIAS = 0x300,
    CONTROL_DITHER_FILTER = 0x10000,

    FEATURE_GAMMA_ON = 0x01,
    FEATURE_GAMMA_OFF = 0x02,
    FEATURE_GAMMA_DITHER_ON = 0x04,
    FEATURE_GAMMA_DITHER_OFF = 0x08,
    FEATURE_DIVOT_ON = 0x10,
    FEATURE_DIVOT_OFF = 0x20,
    FEATURE_DITHER_FILTER_ON = 0x40,
    FEATURE_DITHER_FILTER_OFF = 0x80,
};

static gpr next_state(uint8_t* rdram) { return GLOBAL_W(VI_NEXT_STATE); }

static void add_flags(uint8_t* rdram, uint16_t flags) {
    const gpr state = next_state(rdram);
    MEM_H(VIDEO_STATE_FLAGS, state) = (int16_t)(MEM_HU(VIDEO_STATE_FLAGS, state) | flags);
}

static void change_control(uint8_t* rdram, int32_t cleared, int32_t added) {
    const gpr state = next_state(rdram);
    MEM_W(VIDEO_STATE_CONTROL, state) = (MEM_W(VIDEO_STATE_CONTROL, state) & ~cleared) | added;
}

static void restore_mode_antialiasing(uint8_t* rdram) {
    const gpr state = next_state(rdram);
    const int32_t mode_control = MEM_W(MODE_CONTROL, MEM_W(VIDEO_STATE_MODE, state));
    MEM_W(VIDEO_STATE_CONTROL, state) = MEM_W(VIDEO_STATE_CONTROL, state) | (mode_control & CONTROL_ANTIALIAS);
}

void sdk_osViSetSpecialFeatures(uint8_t* rdram, recomp_context* ctx) {
    static const struct { int32_t on, off, control; } k_switches[] = {
        {FEATURE_GAMMA_ON, FEATURE_GAMMA_OFF, CONTROL_GAMMA},
        {FEATURE_GAMMA_DITHER_ON, FEATURE_GAMMA_DITHER_OFF, CONTROL_GAMMA_DITHER},
        {FEATURE_DIVOT_ON, FEATURE_DIVOT_OFF, CONTROL_DIVOT}};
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
    add_flags(rdram, VIDEO_FLAG_CONTROL);
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void sdk_osViBlack(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t black = (uint8_t)ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    const gpr state = next_state(rdram);
    const uint16_t flags = MEM_HU(VIDEO_STATE_FLAGS, state);
    MEM_H(VIDEO_STATE_FLAGS, state) = (int16_t)(black ? flags | VIDEO_FLAG_BLACK : flags & ~VIDEO_FLAG_BLACK);
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void sdk_osViSetMode(uint8_t* rdram, recomp_context* ctx) {
    const int32_t mode = (int32_t)ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(VIDEO_STATE_MODE, next_state(rdram)) = mode;
    MEM_H(VIDEO_STATE_FLAGS, next_state(rdram)) = VIDEO_FLAG_MODE;
    const gpr state = next_state(rdram);
    MEM_W(VIDEO_STATE_CONTROL, state) = MEM_W(MODE_CONTROL, MEM_W(VIDEO_STATE_MODE, state));
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void sdk_osViSetEvent(uint8_t* rdram, recomp_context* ctx) {
    const int32_t queue = (int32_t)ctx->r4;
    const int32_t message = (int32_t)ctx->r5;
    const int16_t retraces = (int16_t)ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(VIDEO_STATE_QUEUE, next_state(rdram)) = queue;
    MEM_W(VIDEO_STATE_MESSAGE, next_state(rdram)) = message;
    MEM_H(VIDEO_STATE_RETRACES, next_state(rdram)) = retraces;
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

static void read_framebuffer(uint8_t* rdram, recomp_context* ctx, gpr state_pointer) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    const gpr framebuffer = MEM_W(VIDEO_STATE_FRAMEBUFFER, POINTEE_W(state_pointer));
    restore_interrupts(rdram, ctx, status);
    ctx->r2 = framebuffer;
    ctx->r29 = caller_stack;
}

void sdk_osViGetCurrentFramebuffer(uint8_t* rdram, recomp_context* ctx) {
    read_framebuffer(rdram, ctx, VI_CURRENT_STATE);
}
void sdk_osViGetNextFramebuffer(uint8_t* rdram, recomp_context* ctx) { read_framebuffer(rdram, ctx, VI_NEXT_STATE); }

void sdk_osViSwapBuffer(uint8_t* rdram, recomp_context* ctx) {
    const int32_t framebuffer = (int32_t)ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(VIDEO_STATE_FRAMEBUFFER, next_state(rdram)) = framebuffer;
    add_flags(rdram, VIDEO_FLAG_FRAMEBUFFER);
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

static void write_manager_message(uint8_t* rdram, gpr message, int16_t type) {
    MEM_H(REQUEST_TYPE, message) = type;
    MEM_B(REQUEST_PRIORITY, message) = 0;
    MEM_W(REQUEST_REPLY_QUEUE, message) = 0;
}

void sdk_osCreateViManager(uint8_t* rdram, recomp_context* ctx) {
    enum { QUEUE_LENGTH = 5 };
    const gpr manager = VIDEO_MANAGER;
    const int32_t priority = (int32_t)ctx->r4;
    if (MEM_W(MANAGER_ACTIVE, manager) != 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    sdk_call(rdram, ctx, AERO_ENTRY(aero_init_timer_list));
    if (!aero_japan) GLOBAL_W(VI_LINE_OFFSET) = 0;
    sdk_call_3(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), VIDEO_QUEUE, VIDEO_MESSAGES, QUEUE_LENGTH);
    write_manager_message(rdram, RETRACE_MESSAGE, REQUEST_VERTICAL_RETRACE);
    write_manager_message(rdram, COUNTER_MESSAGE, REQUEST_COUNTER);
    sdk_call_3(rdram, ctx, AERO_ENTRY(osSetEventMesg), OS_EVENT_VI, VIDEO_QUEUE, RETRACE_MESSAGE);
    sdk_call_3(rdram, ctx, AERO_ENTRY(osSetEventMesg), OS_EVENT_COUNTER, VIDEO_QUEUE, COUNTER_MESSAGE);
    const int32_t previous = raise_priority(rdram, ctx, priority);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(MANAGER_ACTIVE, manager) = 1;
    MEM_W(MANAGER_THREAD, manager) = (int32_t)VIDEO_THREAD;
    MEM_W(MANAGER_COMMAND_QUEUE, manager) = (int32_t)VIDEO_QUEUE;
    MEM_W(MANAGER_EVENT_QUEUE, manager) = (int32_t)VIDEO_QUEUE;
    MEM_W(MANAGER_ACCESS_QUEUE, manager) = 0;
    MEM_W(MANAGER_CARTRIDGE_DMA, manager) = 0;
    MEM_W(MANAGER_DEVICE_DMA, manager) = 0;
    create_manager_thread(
        rdram, ctx, (ManagerThread){VIDEO_THREAD, VIDEO_STACK, AERO_ENTRY(aero_run_video_manager), manager, priority});
    sdk_call(rdram, ctx, AERO_ENTRY(aero_init_video_state));
    sdk_call_1(rdram, ctx, AERO_ENTRY(osStartThread), VIDEO_THREAD);
    restore_interrupts(rdram, ctx, status);
    return_to_priority(rdram, ctx, previous);
    ctx->r29 = caller_stack;
}

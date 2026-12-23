#include "aero_guest.h"

extern void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
extern void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);
extern void osViSetSpecialFeatures_recomp(uint8_t* rdram, recomp_context* ctx);

#define SEGMENT_SOURCE_1    AERO_GUEST(0x8008B840u, 0x8008B3E0u)
#define SEGMENT_SOURCE_4    AERO_GUEST(0x8008B844u, 0x8008B3E4u)
#define FRAME_TICKS         AERO_GUEST(0x8008B848u, 0x8008B3E8u)
#define RENDER_ENABLED      AERO_GUEST(0x8008B84Cu, 0x8008B3ECu)
#define FRAMES_IN_FLIGHT    AERO_GUEST(0x8008B850u, 0x8008B3F0u)
#define FRAME_INDEX         AERO_GUEST(0x8008B854u, 0x8008B3F4u)
#define FRAMES_READY        AERO_GUEST(0x8008B858u, 0x8008B3F8u)
#define FRAMEBUFFER_INDEX   AERO_GUEST(0x8008B85Cu, 0x8008B3FCu)
#define FRAMEBUFFER_LAST    AERO_GUEST(0x8008B860u, 0x8008B400u)
#define SEGMENT_TABLE       AERO_GUEST(0x8008B870u, 0x8008B410u)
#define RSP_RESET_PENDING   AERO_GUEST(0x8008B8B0u, 0x8008B450u)
#define DISPLAY_LIST_HOLDER AERO_GUEST(0x8016C508u, 0x80169508u)
#define LIGHT_TABLE         AERO_GUEST(0x8016C50Cu, 0x8016950Cu)
#define MATRIX_CURSOR       AERO_GUEST(0x8016C510u, 0x80169510u)
#define PROJECTION_CURSOR   AERO_GUEST(0x8016C514u, 0x80169514u)
#define FRAMES              AERO_GUEST(0x8016C518u, 0x80169518u)
#define SCENE_CURRENT       AERO_GUEST(0x8013FF80u, 0x8013D000u)
#define SCENE_REQUESTED     AERO_GUEST(0x8013FF84u, 0x8013D004u)
#define HUD_STATE           AERO_GUEST(0x8019DDF0u, 0x8019ADF0u)
#define CREDITS_FINISHED    AERO_GUEST(0x80092D40u, 0x80090CA0u)
#define CREDITS_STATE       AERO_GUEST(0x8019F008u, 0x8019C008u)
#define SCHEDULER           AERO_GUEST(0x801A8868u, 0x801A5888u)
#define SCHEDULER_CLIENT    AERO_GUEST(0x801AAAF8u, 0x801A7B18u)
#define SCHEDULER_QUEUE     AERO_GUEST(0x801AAAF0u, 0x801A7B10u)
#define FRAME_QUEUE         AERO_GUEST(0x801A8750u, 0x801A5770u)
#define DEPTH_BUFFER        ((gpr)(int32_t)0x801DA800u)

enum {
    FRAME_COUNT = 2,
    FRAME_SIZE = 0x18BE0,
    FRAME_VIEWPORTS = 0x58,
    FRAME_LIGHTS = 0x98,
    FRAME_PROJECTIONS = 0x3B8,
    FRAME_MATRICES = 0x7B8,
    FRAME_DISPLAY_LIST = 0x6BB8,
    FRAME_MESSAGE = 0x18BB8,
    FRAME_FRAMEBUFFER = 0x18BD8,

    FRAMEBUFFER_COUNT = 3,
    FRAMEBUFFER_SIZE = 0x25800,
    SEGMENT_COUNT = 16,
    CLEAR_COLOR_WORD = 0x00010001,
    UCODE_LINE = 6,
    UCODE_F3DEX = 7,
};

static uint32_t physical_address(uint8_t* rdram, recomp_context* ctx, gpr address) {
    ctx->r4 = address;
    osVirtualToPhysical_recomp(rdram, ctx);
    return (uint32_t)ctx->r2;
}

static void set_segment(uint8_t* rdram, recomp_context* ctx, int32_t segment, uint32_t address) {
    ctx->r4 = segment;
    ctx->r5 = (gpr)(int32_t)address;
    AERO_CALL(0x8001F150u, 0x8001F9F0u);
}

void aero_init_render_frames(uint8_t* rdram, recomp_context* ctx) {
    enum { STACK_SIZE = 0x18, SCHEDULER_MESSAGE_DONE = 2, STATE_VI_FEATURES = 0x08, VI_FEATURES = 0x5A };
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -STACK_SIZE);
    for (int32_t i = 0; i < FRAME_COUNT; ++i) {
        MEM_H(FRAME_MESSAGE, ADD32(FRAMES, i * FRAME_SIZE)) = SCHEDULER_MESSAGE_DONE;
    }
    MEM_W(STATE_VI_FEATURES, HUD_STATE) = VI_FEATURES;
    ctx->r4 = VI_FEATURES;
    osViSetSpecialFeatures_recomp(rdram, ctx);
    ctx->r29 = caller_stack;
}

static void render_frame(uint8_t* rdram, recomp_context* ctx) {
    const gpr frame = ADD32(FRAMES, (int32_t)((uint32_t)MEM_W(0, FRAME_INDEX) * FRAME_SIZE));
    MEM_W(FRAME_FRAMEBUFFER, frame) = (int32_t)(0x80200000u +
        (uint32_t)MEM_W(0, FRAMEBUFFER_INDEX) * FRAMEBUFFER_SIZE);

    set_segment(rdram, ctx, 1, physical_address(rdram, ctx, MEM_W(0, SEGMENT_SOURCE_1)));
    set_segment(rdram, ctx, 2, physical_address(rdram, ctx, ADD32(frame, FRAME_VIEWPORTS)));
    set_segment(rdram, ctx, 3, (uint32_t)MEM_W(FRAME_FRAMEBUFFER, frame) + 0x80000000u);
    set_segment(rdram, ctx, 4, physical_address(rdram, ctx, MEM_W(0, SEGMENT_SOURCE_4)));

    ctx->r4 = frame;
    AERO_CALL(0x8001E8D8u, 0x8001F178u);
    ctx->r5 = ctx->r2;
    ctx->r4 = frame;
    ctx->r6 = UCODE_F3DEX;
    AERO_CALL(0x8001EB1Cu, 0x8001F3C8u);

    MEM_W(0, FRAME_INDEX) = (MEM_W(0, FRAME_INDEX) + 1) & 1;
    MEM_W(0, FRAMES_IN_FLIGHT) = (int32_t)((uint32_t)MEM_W(0, FRAMES_IN_FLIGHT) + 1);
    const int32_t framebuffer = MEM_W(0, FRAMEBUFFER_INDEX);
    MEM_W(0, FRAMEBUFFER_LAST) = framebuffer;
    MEM_W(0, FRAMEBUFFER_INDEX) = (framebuffer + 1) % FRAMEBUFFER_COUNT;
}

void aero_render_game_frame(uint8_t* rdram, recomp_context* ctx) {
    enum { STACK_SIZE = 0x20 };
    if (MEM_W(0, RENDER_ENABLED) == 0) return;
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -STACK_SIZE);
    if (MEM_W(0, FRAMES_READY) == 0) {
        AERO_CALL(0x8001E4E0u, 0x8001ED60u);
        MEM_W(0, FRAMES_READY) = 1;
    }
    if ((uint32_t)MEM_W(0, FRAMES_IN_FLIGHT) < FRAME_COUNT) {
        render_frame(rdram, ctx);
    }
    MEM_W(0, FRAME_TICKS) = (int32_t)((uint32_t)MEM_W(0, FRAME_TICKS) + 1);
    ctx->r29 = caller_stack;
}

static void clear_buffers(uint8_t* rdram, recomp_context* ctx, gpr frame) {
    ctx->r4 = frame;
    ctx->r5 = DISPLAY_LIST_HOLDER;
    ctx->r6 = CLEAR_COLOR_WORD;
    AERO_CALL(0x8001EC78u, 0x8001F524u);
}

static void draw_credits(uint8_t* rdram, recomp_context* ctx) {
    ctx->r4 = SCHEDULER;
    ctx->r5 = SCHEDULER_CLIENT;
    AERO_CALL(0x80064B8Cu, 0x800654F0u);
    ctx->r4 = DISPLAY_LIST_HOLDER;
    ctx->r5 = CREDITS_STATE;
    ctx->r6 = 0;
    AERO_CALL(0x80060C20u, 0x80061590u);
    ctx->r4 = SCHEDULER;
    ctx->r5 = SCHEDULER_CLIENT;
    ctx->r6 = FRAME_QUEUE;
    AERO_CALL(0x80064B3Cu, 0x8006549Cu);
}

static void draw_final_scene(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_BU(0, CREDITS_FINISHED) != 0) {
        AERO_CALL(0x80062154u, 0x80062A98u);
        return;
    }
    ctx->r4 = DISPLAY_LIST_HOLDER;
    AERO_CALL(0x80061D00u, 0x80062640u);
    if (ctx->r2 == 0) {
        MEM_B(0, CREDITS_FINISHED) = 1;
        MEM_W(0, SCENE_REQUESTED) = 0;
    }
}

static void draw_scene(uint8_t* rdram, recomp_context* ctx, gpr frame) {
    switch (MEM_W(0, SCENE_CURRENT)) {
        case 0:
            clear_buffers(rdram, ctx, frame);
            AERO_CALL(0x8001F01Cu, 0x8001F8C4u);
            break;
        case 2:
            ctx->r4 = frame;
            AERO_CALL(0x8001F040u, 0x8001F8E8u);
            break;
        case 3:
            clear_buffers(rdram, ctx, frame);
            AERO_CALL(0x8001F0B4u, 0x8001F95Cu);
            break;
        case 4:
            clear_buffers(rdram, ctx, frame);
            AERO_CALL(0x8001F0D8u, 0x8001F980u);
            break;
        case 5:
            ctx->r4 = frame;
            AERO_CALL(0x80022408u, 0x80022E38u);
            break;
        case 6:
            clear_buffers(rdram, ctx, frame);
            AERO_CALL(0x8001F10Cu, 0x8001F9B4u);
            break;
        case 7:
            clear_buffers(rdram, ctx, frame);
            draw_credits(rdram, ctx);
            break;
        case 8:
            clear_buffers(rdram, ctx, frame);
            ctx->r4 = DISPLAY_LIST_HOLDER;
            ctx->r5 = MATRIX_CURSOR;
            ctx->r6 = LIGHT_TABLE;
            AERO_CALL(0x8004EE50u, 0x80050190u);
            break;
        case 9:
            clear_buffers(rdram, ctx, frame);
            draw_final_scene(rdram, ctx);
            break;
        default:
            break;
    }
}

void aero_build_frame_display_list(uint8_t* rdram, recomp_context* ctx) {
    enum { STACK_SIZE = 0x20 };
    const gpr caller_stack = ctx->r29;
    const gpr frame = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -STACK_SIZE);
    const gpr start = ADD32(frame, FRAME_DISPLAY_LIST);
    MEM_W(0, LIGHT_TABLE) = (int32_t)ADD32(frame, FRAME_LIGHTS);
    MEM_W(0, MATRIX_CURSOR) = (int32_t)ADD32(frame, FRAME_MATRICES);
    MEM_W(0, PROJECTION_CURSOR) = (int32_t)ADD32(frame, FRAME_PROJECTIONS);
    MEM_W(0, DISPLAY_LIST_HOLDER) = (int32_t)start;
    ctx->r4 = DISPLAY_LIST_HOLDER;
    AERO_CALL(0x8001F174u, 0x8001FA14u);
    draw_scene(rdram, ctx, frame);
    ctx->r4 = DISPLAY_LIST_HOLDER;
    AERO_CALL(0x8001F2BCu, 0x8001FB5Cu);
    AERO_CALL(0x8006CCD0u, 0x8006DDB0u);
    ctx->r2 = (gpr)(int64_t)((int32_t)SUB32(MEM_W(0, DISPLAY_LIST_HOLDER), start) >> 3);
    ctx->r29 = caller_stack;
}

void aero_submit_graphics_task(uint8_t* rdram, recomp_context* ctx) {
    enum {
        STACK_SIZE = 0x18,
        TASK_NEXT = 0x00, TASK_FLAGS = 0x08, TASK_FRAMEBUFFER = 0x0C,
        TASK_TYPE = 0x10, TASK_SP_FLAGS = 0x14, TASK_BOOT = 0x18, TASK_BOOT_SIZE = 0x1C,
        TASK_UCODE = 0x20, TASK_UCODE_SIZE = 0x24, TASK_DATA = 0x28, TASK_DATA_SIZE = 0x2C,
        TASK_DRAM_STACK = 0x30, TASK_DRAM_STACK_SIZE = 0x34,
        TASK_OUTPUT = 0x38, TASK_OUTPUT_END = 0x3C,
        TASK_DISPLAY_LIST = 0x40, TASK_DISPLAY_LIST_SIZE = 0x44,
        TASK_YIELD = 0x48, TASK_YIELD_SIZE = 0x4C, TASK_QUEUE = 0x50, TASK_MESSAGE = 0x54,
        M_GFXTASK = 1, SCHEDULER_FLAGS = 0xE3,
    };
    const gpr caller_stack = ctx->r29;
    const gpr task = ctx->r4;
    const uint32_t commands = (uint32_t)ctx->r5;
    const int32_t ucode = (int32_t)ctx->r6;
    ctx->r29 = ADD32(caller_stack, -STACK_SIZE);

    MEM_W(TASK_TYPE, task) = M_GFXTASK;
    MEM_W(TASK_SP_FLAGS, task) = 0;
    MEM_W(TASK_BOOT, task) = (int32_t)AERO_ADDR(0x8007BE00u, 0x8007BB90u);
    MEM_W(TASK_BOOT_SIZE, task) = 0xD0;
    if (ucode == UCODE_LINE || ucode == UCODE_F3DEX) {
        MEM_W(TASK_UCODE, task) = (int32_t)(ucode == UCODE_LINE ? AERO_ADDR(0x8007BED0u, 0x8007BC60u)
                                                                : AERO_ADDR(0x8007D300u, 0x8007D090u));
        MEM_W(TASK_DATA, task) = (int32_t)(ucode == UCODE_LINE ? AERO_ADDR(0x800C6A10u, 0x800C3B00u)
                                                               : AERO_ADDR(0x800C7210u, 0x800C4300u));
        MEM_W(TASK_OUTPUT, task) = (int32_t)AERO_ADDR(0x801AE660u, 0x801AB600u);
        MEM_W(TASK_OUTPUT_END, task) = (int32_t)AERO_ADDR(0x801AEE60u, 0x801ABE00u);
    }
    MEM_W(TASK_UCODE_SIZE, task) = 0x1000;
    MEM_W(TASK_DATA_SIZE, task) = 0x800;
    MEM_W(TASK_DRAM_STACK, task) = (int32_t)AERO_ADDR(0x801AEE70u, 0x801ABE10u);
    MEM_W(TASK_DRAM_STACK_SIZE, task) = 0x400;
    MEM_W(TASK_DISPLAY_LIST, task) = (int32_t)ADD32(task, FRAME_DISPLAY_LIST);
    MEM_W(TASK_DISPLAY_LIST_SIZE, task) = (int32_t)(commands * 8);
    MEM_W(TASK_YIELD, task) = (int32_t)AERO_ADDR(0x801AF270u, 0x801AC210u);
    MEM_W(TASK_YIELD_SIZE, task) = 0xC00;
    MEM_W(TASK_NEXT, task) = 0;
    MEM_W(TASK_FLAGS, task) = SCHEDULER_FLAGS;
    MEM_W(TASK_QUEUE, task) = (int32_t)FRAME_QUEUE;
    MEM_W(TASK_MESSAGE, task) = (int32_t)ADD32(task, FRAME_MESSAGE);
    MEM_W(TASK_FRAMEBUFFER, task) = MEM_W(FRAME_FRAMEBUFFER, task);

    ctx->r4 = MEM_W(0, SCHEDULER_QUEUE);
    ctx->r5 = task;
    ctx->r6 = 1;
    osSendMesg_recomp(rdram, ctx);
    ctx->r29 = caller_stack;
}

static gpr fill_buffer(uint8_t* rdram, recomp_context* ctx, gpr command, gpr image, uint32_t fill) {
    command = aero_guest_write_command(rdram, command, 0xE7000000u, 0);
    MEM_W(0, command) = (int32_t)0xFF10013Fu;
    const gpr next = ADD32(command, 8);
    MEM_W(4, command) = (int32_t)physical_address(rdram, ctx, image);
    command = aero_guest_write_command(rdram, next, 0xF7000000u, fill);
    return aero_guest_write_command(rdram, command, 0xF64FC3BCu, 0);
}

void aero_clear_frame_buffers(uint8_t* rdram, recomp_context* ctx) {
    enum { STACK_SIZE = 0x40 };
    const gpr caller_stack = ctx->r29;
    const gpr frame = ctx->r4;
    const gpr holder = ctx->r5;
    const uint32_t fill = (uint32_t)ctx->r6;
    ctx->r29 = ADD32(caller_stack, -STACK_SIZE);
    gpr command = MEM_W(0, holder);
    command = aero_guest_write_command(rdram, command, 0xE7000000u, 0);
    command = aero_guest_write_command(rdram, command, 0xBA001402u, 0x00300000u);
    command = aero_guest_write_command(rdram, command, 0xB900031Du, 0);
    command = fill_buffer(rdram, ctx, command, DEPTH_BUFFER, 0xFFFCFFFCu);
    command = fill_buffer(rdram, ctx, command, MEM_W(FRAME_FRAMEBUFFER, frame), fill);
    MEM_W(0, holder) = (int32_t)command;
    ctx->r29 = caller_stack;
}

void aero_set_segment(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t segment = (uint32_t)ctx->r4;
    if (segment != 0 && segment < SEGMENT_COUNT) {
        MEM_W(segment * 4, SEGMENT_TABLE) = (int32_t)ctx->r5;
    }
}

void aero_begin_display_list(uint8_t* rdram, recomp_context* ctx) {
    enum { STACK_SIZE = 0x40 };
    const gpr caller_stack = ctx->r29;
    const gpr holder = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -STACK_SIZE);
    gpr command = MEM_W(0, holder);
    command = aero_guest_write_command(rdram, command, 0xBC000006u, 0);
    for (uint32_t segment = 1; segment < SEGMENT_COUNT; ++segment) {
        command = aero_guest_write_command(rdram, command, 0xBC000006u | (segment << 10),
                                           (uint32_t)MEM_W(segment * 4, SEGMENT_TABLE));
    }
    if (MEM_W(0, RSP_RESET_PENDING) != 0) {
        command = aero_guest_write_command(rdram, command, 0x06000000u,
                                           AERO_ADDR(0x80099020u, 0x80096890u));
        MEM_W(0, RSP_RESET_PENDING) = 0;
    }
    command = aero_guest_write_command(rdram, command, 0x06000000u, AERO_ADDR(0x80099160u, 0x800969D0u));
    command = aero_guest_write_command(rdram, command, 0x06000000u, AERO_ADDR(0x80099108u, 0x80096978u));
    command = aero_guest_write_command(rdram, command, 0xED000000u, 0x005003C0u);
    MEM_W(0, command) = (int32_t)0xFE000000u;
    MEM_W(4, command) = (int32_t)physical_address(rdram, ctx, DEPTH_BUFFER);
    command = aero_guest_write_command(rdram, ADD32(command, 8), 0xBA001701u, 0);
    MEM_W(0, holder) = (int32_t)command;
    ctx->r29 = caller_stack;
}

void aero_end_display_list(uint8_t* rdram, recomp_context* ctx) {
    const gpr holder = ctx->r4;
    gpr command = MEM_W(0, holder);
    command = aero_guest_write_command(rdram, command, 0xE9000000u, 0);
    MEM_W(0, holder) = (int32_t)aero_guest_write_command(rdram, command, 0xB8000000u, 0);
}

void aero_emit_clip_ratio(uint8_t* rdram, recomp_context* ctx) {
    const gpr holder = ctx->r4;
    const uint32_t ratio = (uint32_t)ctx->r5;
    if (ratio < 1 || ratio > 6) return;
    gpr command = MEM_W(0, holder);
    command = aero_guest_write_command(rdram, command, 0xBC000404u, ratio);
    command = aero_guest_write_command(rdram, command, 0xBC000C04u, ratio);
    command = aero_guest_write_command(rdram, command, 0xBC001404u, 0x10000u - ratio);
    MEM_W(0, holder) = (int32_t)aero_guest_write_command(rdram, command, 0xBC001C04u, 0x10000u - ratio);
}

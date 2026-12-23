#include "aero_guest_math.h"
#include "aero_guest_sdk.h"

#define CLEAR_MEMORY       AERO_ADDR(0x8006C4A0u, 0x8006D260u)
#define RUN_TIMERS         AERO_ADDR(0x80076DACu, 0x80077C6Cu)

#define TV_TYPE            AERO_GUEST(0x80000300u, 0x80000300u)

#define VI_STATES          AERO_GUEST(0x80094BF0u, 0x80092380u)
#define VI_CURRENT_STATE   AERO_GUEST(0x80094C50u, 0x800923E0u)
#define VI_NEXT_STATE      AERO_GUEST(0x80094C54u, 0x800923E4u)
#define VI_CLOCK           AERO_GUEST(0x800923E8u, 0x800923E8u)
#define VI_PAL_MODE        AERO_GUEST(0x80094CA0u, 0x80092740u)
#define VI_MPAL_MODE       AERO_GUEST(0x80094CF0u, 0x80092790u)
#define VI_NTSC_MODE       AERO_GUEST(0x80094D40u, 0x800927E0u)
#define VI_LINE_OFFSET     AERO_GUEST(0x8009369Cu, 0x8009369Cu)
#define VI_RETRACES_LEFT   AERO_GUEST(0x801AC0C0u, 0x801A8EB0u)
#define SYSTEM_TIME        AERO_GUEST(0x801AD330u, 0x801AB150u)
#define LAST_COUNT         AERO_GUEST(0x801AD338u, 0x801AB158u)
#define RETRACE_COUNT      AERO_GUEST(0x801AD33Cu, 0x801AB15Cu)

#define SP_DMA_SPMEM       AERO_GUEST(0xA4040000u, 0xA4040000u)
#define SP_DMA_RDRAM       AERO_GUEST(0xA4040004u, 0xA4040004u)
#define SP_DMA_TO_SP       AERO_GUEST(0xA4040008u, 0xA4040008u)
#define SP_DMA_TO_RDRAM    AERO_GUEST(0xA404000Cu, 0xA404000Cu)
#define SP_STATUS          AERO_GUEST(0xA4040010u, 0xA4040010u)
#define SP_PROGRAM_COUNTER AERO_GUEST(0xA4080000u, 0xA4080000u)
#define DP_STATUS          AERO_GUEST(0xA410000Cu, 0xA410000Cu)
#define VI_REGISTERS       AERO_GUEST(0xA4400000u, 0xA4400000u)
#define AI_STATUS          AERO_GUEST(0xA450000Cu, 0xA450000Cu)
#define SI_DMA_RDRAM       AERO_GUEST(0xA4800000u, 0xA4800000u)
#define SI_DMA_TO_RDRAM    AERO_GUEST(0xA4800004u, 0xA4800004u)
#define SI_DMA_TO_PIF      AERO_GUEST(0xA4800010u, 0xA4800010u)
#define SI_STATUS          AERO_GUEST(0xA4800018u, 0xA4800018u)

enum {
    DEVICE_FAILED = -1,
    DEVICE_READ = 0,
    DEVICE_WRITE = 1,

    SP_HALTED = 0x1,
    SP_DMA_ACTIVE = 0x1C,
    DP_DMA_ACTIVE = 0x100,
    SI_ACTIVE = 0x3,

    VI_CONTROL = 0x00,
    VI_ORIGIN = 0x04,
    VI_WIDTH = 0x08,
    VI_INTERRUPT_LINE = 0x0C,
    VI_CURRENT_LINE = 0x10,
    VI_BURST = 0x14,
    VI_VERTICAL_SYNC = 0x18,
    VI_HORIZONTAL_SYNC = 0x1C,
    VI_LEAP = 0x20,
    VI_HORIZONTAL_START = 0x24,
    VI_VERTICAL_START = 0x28,
    VI_VERTICAL_BURST = 0x2C,
    VI_X_SCALE = 0x30,
    VI_Y_SCALE = 0x34,

    STATE_FLAGS = 0x00,
    STATE_RETRACES = 0x02,
    STATE_FRAMEBUFFER = 0x04,
    STATE_MODE = 0x08,
    STATE_CONTROL = 0x0C,
    STATE_QUEUE = 0x10,
    STATE_MESSAGE = 0x14,
    STATE_X_SCALE = 0x20,
    STATE_Y_FACTOR = 0x24,
    STATE_LINE = 0x28,
    STATE_Y_SCALE = 0x2C,
    STATE_SIZE = 0x30,

    FLAG_KEEP_X_SCALE = 0x02,
    FLAG_KEEP_Y_FACTOR = 0x04,
    FLAG_BLACK = 0x20,
    FLAG_REPEAT_LINE = 0x40,
    FLAG_FADE = 0x80,
    SCALE_MASK = 0xFFF,

    MODE_CONTROL = 0x04,
    MODE_WIDTH = 0x08,
    MODE_BURST = 0x0C,
    MODE_VERTICAL_SYNC = 0x10,
    MODE_HORIZONTAL_SYNC = 0x14,
    MODE_LEAP = 0x18,
    MODE_HORIZONTAL_START = 0x1C,
    MODE_X_SCALE = 0x20,
    MODE_FIELDS = 0x28,
    FIELD_ORIGIN = 0x00,
    FIELD_Y_SCALE = 0x04,
    FIELD_VERTICAL_START = 0x08,
    FIELD_VERTICAL_BURST = 0x0C,
    FIELD_INTERRUPT_LINE = 0x10,
    FIELD_SIZE = 0x14,
};

static gpr physical_address(uint8_t* rdram, recomp_context* ctx, gpr address) {
    ctx->r4 = address;
    LOOKUP_FUNC(SDK_OS_VIRTUAL_TO_PHYSICAL)(rdram, ctx);
    return ctx->r2;
}

void aero_exchange_float_status(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->r2 = get_cop1_cs();
    set_cop1_cs(ctx->r4);
}

void aero_is_audio_full(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = MEM_W(0, AI_STATUS) < 0; }

void aero_get_sp_status(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = MEM_W(0, SP_STATUS); }

void aero_set_sp_status(uint8_t* rdram, recomp_context* ctx) { MEM_W(0, SP_STATUS) = (int32_t)ctx->r4; }

void aero_set_sp_program_counter(uint8_t* rdram, recomp_context* ctx) {
    const int halted = (MEM_W(0, SP_STATUS) & SP_HALTED) != 0;
    if (halted) MEM_W(0, SP_PROGRAM_COUNTER) = (int32_t)ctx->r4;
    ctx->r2 = halted ? 0 : DEVICE_FAILED;
}

static int is_sp_busy(uint8_t* rdram) { return (MEM_W(0, SP_STATUS) & SP_DMA_ACTIVE) != 0; }

void aero_is_sp_busy(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = is_sp_busy(rdram); }

void aero_start_sp_dma(uint8_t* rdram, recomp_context* ctx) {
    const gpr direction = ctx->r4;
    const int32_t last_byte = (int32_t)ctx->r7 - 1;
    if (is_sp_busy(rdram)) {
        ctx->r2 = DEVICE_FAILED;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    MEM_W(0, SP_DMA_SPMEM) = (int32_t)ctx->r5;
    MEM_W(0, SP_DMA_RDRAM) = (int32_t)physical_address(rdram, ctx, ctx->r6);
    MEM_W(0, direction == DEVICE_READ ? SP_DMA_TO_RDRAM : SP_DMA_TO_SP) = last_byte;
    ctx->r2 = 0;
    ctx->r29 = caller_stack;
}

void aero_is_dp_busy(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = (MEM_W(0, DP_STATUS) & DP_DMA_ACTIVE) != 0; }

static int is_serial_busy(uint8_t* rdram) { return (MEM_W(0, SI_STATUS) & SI_ACTIVE) != 0; }

void aero_is_serial_busy(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = is_serial_busy(rdram); }

static gpr serial_address(gpr address) { return (gpr)(int32_t)((uint32_t)address | 0xA0000000u); }

void aero_read_serial_word(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = DEVICE_FAILED;
    if (is_serial_busy(rdram)) return;
    const int32_t value = MEM_W(0, serial_address(ctx->r4));
    MEM_W(0, ctx->r5) = value;
    ctx->r2 = 0;
}

void aero_write_serial_word(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = DEVICE_FAILED;
    if (is_serial_busy(rdram)) return;
    MEM_W(0, serial_address(ctx->r4)) = (int32_t)ctx->r5;
    ctx->r2 = 0;
}

void aero_start_serial_dma(uint8_t* rdram, recomp_context* ctx) {
    enum { PIF_BUFFER = 0x1FC007C0, PIF_BUFFER_SIZE = 0x40 };
    const gpr direction = ctx->r4;
    const gpr buffer = ctx->r5;
    if (is_serial_busy(rdram)) {
        ctx->r2 = DEVICE_FAILED;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    if (direction == DEVICE_WRITE) {
        aero_guest_call(rdram, ctx, SDK_OS_WRITEBACK_D_CACHE, buffer, PIF_BUFFER_SIZE, ctx->r6, ctx->r7);
    }
    MEM_W(0, SI_DMA_RDRAM) = (int32_t)physical_address(rdram, ctx, buffer);
    MEM_W(0, direction == DEVICE_READ ? SI_DMA_TO_RDRAM : SI_DMA_TO_PIF) = PIF_BUFFER;
    if (direction == DEVICE_READ) {
        aero_guest_call(rdram, ctx, SDK_OS_INVAL_D_CACHE, buffer, PIF_BUFFER_SIZE, ctx->r6, ctx->r7);
    }
    ctx->r2 = 0;
    ctx->r29 = caller_stack;
}

static void set_video_register(uint8_t* rdram, int32_t offset, int32_t value) { MEM_W(offset, VI_REGISTERS) = value; }

static void show_next_picture(uint8_t* rdram, recomp_context* ctx) {
    const gpr state = MEM_W(0, VI_NEXT_STATE);
    const int32_t odd_field = MEM_W(VI_CURRENT_LINE, VI_REGISTERS) & 1;
    const gpr mode = MEM_W(STATE_MODE, state);
    const gpr field = ADD32(mode, MODE_FIELDS + odd_field * FIELD_SIZE);
    const uint32_t picture = (uint32_t)physical_address(rdram, ctx, MEM_W(STATE_FRAMEBUFFER, state));
    uint32_t origin = MEM_W(FIELD_ORIGIN, field) + picture;

    const uint32_t mode_x_scale = MEM_W(MODE_X_SCALE, mode);
    MEM_W(STATE_X_SCALE, state) = MEM_HU(STATE_FLAGS, state) & FLAG_KEEP_X_SCALE
                                      ? MEM_W(STATE_X_SCALE, state) | (mode_x_scale & ~SCALE_MASK)
                                      : mode_x_scale;

    if (MEM_HU(STATE_FLAGS, state) & FLAG_KEEP_Y_FACTOR) {
        const float factor = aero_guest_load_f32(rdram, state, STATE_Y_FACTOR);
        const uint32_t scale = MEM_W(FIELD_Y_SCALE, field) & SCALE_MASK;
        MEM_W(STATE_Y_SCALE, state) = aero_float_to_u32(factor * (float)scale);
        MEM_W(STATE_Y_SCALE, state) = MEM_W(STATE_Y_SCALE, state) | (MEM_W(FIELD_Y_SCALE, field) & ~SCALE_MASK);
    } else {
        MEM_W(STATE_Y_SCALE, state) = MEM_W(FIELD_Y_SCALE, field);
    }

    uint32_t vertical_start = 0;
    if (!aero_japan) {
        const uint32_t offset = MEM_W(0, VI_LINE_OFFSET);
        vertical_start = MEM_W(FIELD_VERTICAL_START, field) - (offset << 16) + offset;
    }
    int32_t horizontal_start = MEM_W(MODE_HORIZONTAL_START, mode);
    if (MEM_HU(STATE_FLAGS, state) & FLAG_BLACK) horizontal_start = 0;
    if (MEM_HU(STATE_FLAGS, state) & FLAG_REPEAT_LINE) {
        MEM_W(STATE_Y_SCALE, state) = 0;
        origin = (uint32_t)physical_address(rdram, ctx, MEM_W(STATE_FRAMEBUFFER, state));
    }
    if (MEM_HU(STATE_FLAGS, state) & FLAG_FADE) {
        const gpr framebuffer = MEM_W(STATE_FRAMEBUFFER, state);
        MEM_W(STATE_Y_SCALE, state) = (MEM_HU(STATE_LINE, state) << 16) & 0x03FF0000;
        origin = (uint32_t)physical_address(rdram, ctx, framebuffer);
    }

    set_video_register(rdram, VI_ORIGIN, (int32_t)origin);
    set_video_register(rdram, VI_WIDTH, MEM_W(MODE_WIDTH, mode));
    set_video_register(rdram, VI_BURST, MEM_W(MODE_BURST, mode));
    set_video_register(rdram, VI_VERTICAL_SYNC, MEM_W(MODE_VERTICAL_SYNC, mode));
    set_video_register(rdram, VI_HORIZONTAL_SYNC, MEM_W(MODE_HORIZONTAL_SYNC, mode));
    set_video_register(rdram, VI_LEAP, MEM_W(MODE_LEAP, mode));
    set_video_register(rdram, VI_HORIZONTAL_START, horizontal_start);
    set_video_register(rdram, VI_VERTICAL_START,
                       aero_japan ? MEM_W(FIELD_VERTICAL_START, field) : (int32_t)vertical_start);
    set_video_register(rdram, VI_VERTICAL_BURST, MEM_W(FIELD_VERTICAL_BURST, field));
    set_video_register(rdram, VI_INTERRUPT_LINE, MEM_W(FIELD_INTERRUPT_LINE, field));
    set_video_register(rdram, VI_X_SCALE, MEM_W(STATE_X_SCALE, state));
    set_video_register(rdram, VI_Y_SCALE, MEM_W(STATE_Y_SCALE, state));
    set_video_register(rdram, VI_CONTROL, MEM_W(STATE_CONTROL, state));

    const gpr finished = MEM_W(0, VI_CURRENT_STATE);
    MEM_W(0, VI_NEXT_STATE) = (int32_t)finished;
    MEM_W(0, VI_CURRENT_STATE) = (int32_t)state;
    for (int32_t offset = 0; offset < STATE_SIZE; offset += 4) MEM_W(offset, finished) = MEM_W(offset, state);
}

void aero_show_next_picture(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x48);
    show_next_picture(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_init_video_state(uint8_t* rdram, recomp_context* ctx) {
    enum { TV_PAL = 0, TV_MPAL = 2, SAFE_LINE = 11, STATES_SIZE = 2 * STATE_SIZE };
    enum { PAL_CLOCK = 0x02F5B2D2, MPAL_CLOCK = 0x02E6025C, NTSC_CLOCK = 0x02E6D354 };
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr current = VI_STATES;
    const gpr next = ADD32(VI_STATES, STATE_SIZE);
    aero_guest_call(rdram, ctx, CLEAR_MEMORY, current, STATES_SIZE, ctx->r6, ctx->r7);
    MEM_W(0, VI_CURRENT_STATE) = (int32_t)current;
    MEM_W(0, VI_NEXT_STATE) = (int32_t)next;
    MEM_H(STATE_RETRACES, next) = 1;
    MEM_H(STATE_RETRACES, current) = 1;
    if (!aero_japan) {
        MEM_W(STATE_FRAMEBUFFER, next) = INT32_MIN;
        MEM_W(STATE_FRAMEBUFFER, current) = INT32_MIN;
    }
    const int32_t tv_type = MEM_W(0, TV_TYPE);
    const gpr mode = tv_type == TV_PAL ? VI_PAL_MODE : tv_type == TV_MPAL ? VI_MPAL_MODE : VI_NTSC_MODE;
    MEM_W(STATE_MODE, next) = (int32_t)mode;
    if (aero_japan) {
        MEM_W(0, VI_CLOCK) = tv_type == TV_PAL ? PAL_CLOCK : tv_type == TV_MPAL ? MPAL_CLOCK : NTSC_CLOCK;
    }
    MEM_H(STATE_FLAGS, next) = FLAG_BLACK;
    MEM_W(STATE_CONTROL, next) = MEM_W(MODE_CONTROL, mode);
    while ((uint32_t)MEM_W(VI_CURRENT_LINE, VI_REGISTERS) >= SAFE_LINE) {}
    set_video_register(rdram, VI_CONTROL, 0);
    aero_show_next_picture(rdram, ctx);
    ctx->r29 = caller_stack;
}

static void reload_retrace_countdown(uint8_t* rdram, gpr state) {
    MEM_H(0, VI_RETRACES_LEFT) = MEM_H(STATE_RETRACES, state);
}

static void count_retrace(uint8_t* rdram, recomp_context* ctx) {
    const uint16_t retraces_left = MEM_HU(0, VI_RETRACES_LEFT) - 1;
    MEM_H(0, VI_RETRACES_LEFT) = (int16_t)retraces_left;
    if (retraces_left == 0) {
        const gpr state = MEM_W(0, VI_CURRENT_STATE);
        const gpr queue = MEM_W(STATE_QUEUE, state);
        if (queue != 0) {
            aero_guest_call(rdram, ctx, SDK_OS_SEND_MESG, queue, MEM_W(STATE_MESSAGE, state), OS_MESG_NOBLOCK, ctx->r7);
        }
        reload_retrace_countdown(rdram, state);
    }
    MEM_W(0, RETRACE_COUNT) = MEM_W(0, RETRACE_COUNT) + 1;
}

static void advance_system_time(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t previous = MEM_W(0, LAST_COUNT);
    LOOKUP_FUNC(SDK_OS_GET_COUNT)(rdram, ctx);
    MEM_W(0, LAST_COUNT) = (int32_t)ctx->r2;
    const uint32_t elapsed = (uint32_t)ctx->r2 - previous;
    const uint32_t low = MEM_W(4, SYSTEM_TIME);
    const uint32_t sum = low + elapsed;
    MEM_W(0, SYSTEM_TIME) = MEM_W(0, SYSTEM_TIME) + (sum < low);
    MEM_W(4, SYSTEM_TIME) = (int32_t)sum;
}

void aero_run_video_manager(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x38, MESSAGE = 0x2C, MANAGER_QUEUE = 0x0C, EVENT_RETRACE = 13, EVENT_TIMER = 14 };
    const gpr manager = ctx->r4;
    aero_guest_enter(ctx, FRAME);
    const gpr message = ADD32(ctx->r29, MESSAGE);
    MEM_W(0, message) = 0;
    reload_retrace_countdown(rdram, MEM_W(0, VI_CURRENT_STATE));
    if (MEM_H(0, VI_RETRACES_LEFT) == 0) MEM_H(0, VI_RETRACES_LEFT) = 1;
    for (;;) {
        aero_guest_call(rdram, ctx, SDK_OS_RECV_MESG, MEM_W(MANAGER_QUEUE, manager), message, OS_MESG_BLOCK, ctx->r7);
        const uint16_t event = MEM_HU(0, MEM_W(0, message));
        if (event == EVENT_RETRACE) {
            aero_show_next_picture(rdram, ctx);
            count_retrace(rdram, ctx);
            advance_system_time(rdram, ctx);
        } else if (event == EVENT_TIMER) {
            LOOKUP_FUNC(RUN_TIMERS)(rdram, ctx);
        }
    }
}

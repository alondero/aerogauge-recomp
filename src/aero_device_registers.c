#include "aero_guest_math.h"
#include "sdk/sdk_kernel.h"

enum {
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

    SCALE_MASK = 0xFFF,
    Y_OFFSET_SHIFT = 16,
    Y_OFFSET_MASK = 0x03FF0000,
};

static gpr physical_address(uint8_t* rdram, recomp_context* ctx, gpr address) {
    ctx->r4 = address;
    LOOKUP_FUNC(AERO_ENTRY(osVirtualToPhysical))(rdram, ctx);
    return ctx->r2;
}

void aero_exchange_float_status(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->r2 = get_cop1_cs();
    set_cop1_cs(ctx->r4);
}

void aero_is_audio_full(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = GLOBAL_W(AI_STATUS) < 0; }

void aero_get_sp_status(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = GLOBAL_W(SP_STATUS); }

void aero_set_sp_status(uint8_t* rdram, recomp_context* ctx) { GLOBAL_W(SP_STATUS) = (int32_t)ctx->r4; }

void aero_set_sp_program_counter(uint8_t* rdram, recomp_context* ctx) {
    const int halted = (GLOBAL_W(SP_STATUS) & SP_HALTED) != 0;
    if (halted) GLOBAL_W(SP_PROGRAM_COUNTER) = (int32_t)ctx->r4;
    ctx->r2 = halted ? 0 : DEVICE_FAILED;
}

static int is_sp_busy(uint8_t* rdram) { return (GLOBAL_W(SP_STATUS) & SP_DMA_ACTIVE) != 0; }

void aero_is_sp_busy(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = is_sp_busy(rdram); }

void aero_start_sp_dma(uint8_t* rdram, recomp_context* ctx) {
    const gpr direction = ctx->r4;
    const int32_t last_byte = (int32_t)ctx->r7 - 1;
    if (is_sp_busy(rdram)) {
        ctx->r2 = DEVICE_FAILED;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    GLOBAL_W(SP_DMA_SPMEM) = (int32_t)ctx->r5;
    GLOBAL_W(SP_DMA_RDRAM) = (int32_t)physical_address(rdram, ctx, ctx->r6);
    POINTEE_W(direction == DEVICE_READ ? SP_DMA_TO_RDRAM : SP_DMA_TO_SP) = last_byte;
    ctx->r2 = 0;
    ctx->r29 = caller_stack;
}

void aero_is_dp_busy(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = (GLOBAL_W(DP_STATUS_REGISTER) & DP_DMA_ACTIVE) != 0;
}

static int is_serial_busy(uint8_t* rdram) { return (GLOBAL_W(SI_STATUS) & SI_ACTIVE) != 0; }

void aero_is_serial_busy(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = is_serial_busy(rdram); }

void aero_read_serial_word(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = DEVICE_FAILED;
    if (is_serial_busy(rdram)) return;
    const int32_t value = POINTEE_W(uncached_address((uint32_t)ctx->r4));
    POINTEE_W(ctx->r5) = value;
    ctx->r2 = 0;
}

void aero_write_serial_word(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = DEVICE_FAILED;
    if (is_serial_busy(rdram)) return;
    POINTEE_W(uncached_address((uint32_t)ctx->r4)) = (int32_t)ctx->r5;
    ctx->r2 = 0;
}

void aero_start_serial_dma(uint8_t* rdram, recomp_context* ctx) {
    enum { PIF_BUFFER = 0x1FC007C0 };
    const gpr direction = ctx->r4;
    const gpr buffer = ctx->r5;
    if (is_serial_busy(rdram)) {
        ctx->r2 = DEVICE_FAILED;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    if (direction == DEVICE_WRITE) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(osWritebackDCache), buffer, SERIAL_BLOCK_SIZE, ctx->r6, ctx->r7);
    }
    GLOBAL_W(SI_DMA_RDRAM) = (int32_t)physical_address(rdram, ctx, buffer);
    POINTEE_W(direction == DEVICE_READ ? SI_DMA_TO_RDRAM : SI_DMA_TO_PIF) = PIF_BUFFER;
    if (direction == DEVICE_READ) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(osInvalDCache), buffer, SERIAL_BLOCK_SIZE, ctx->r6, ctx->r7);
    }
    ctx->r2 = 0;
    ctx->r29 = caller_stack;
}

static void set_video_register(uint8_t* rdram, int32_t offset, int32_t value) { MEM_W(offset, VI_REGISTERS) = value; }

static void show_next_picture(uint8_t* rdram, recomp_context* ctx) {
    const gpr state = GLOBAL_W(VI_NEXT_STATE);
    const int32_t odd_field = MEM_W(VI_CURRENT_LINE, VI_REGISTERS) & 1;
    const gpr mode = MEM_W(VIDEO_STATE_MODE, state);
    const gpr field = ADD32(mode, MODE_FIELDS + odd_field * FIELD_SIZE);
    const uint32_t picture = (uint32_t)physical_address(rdram, ctx, MEM_W(VIDEO_STATE_FRAMEBUFFER, state));
    uint32_t origin = MEM_W(FIELD_ORIGIN, field) + picture;

    const uint32_t mode_x_scale = MEM_W(MODE_X_SCALE, mode);
    MEM_W(VIDEO_STATE_X_SCALE, state) = MEM_HU(VIDEO_STATE_FLAGS, state) & VIDEO_FLAG_X_SCALE
                                      ? MEM_W(VIDEO_STATE_X_SCALE, state) | (mode_x_scale & ~SCALE_MASK)
                                      : mode_x_scale;

    if (MEM_HU(VIDEO_STATE_FLAGS, state) & VIDEO_FLAG_Y_FACTOR) {
        const float factor = aero_guest_load_f32(rdram, state, VIDEO_STATE_Y_FACTOR);
        const uint32_t scale = MEM_W(FIELD_Y_SCALE, field) & SCALE_MASK;
        MEM_W(VIDEO_STATE_Y_SCALE, state) = aero_float_to_u32(factor * (float)scale);
        MEM_W(VIDEO_STATE_Y_SCALE, state) =
            MEM_W(VIDEO_STATE_Y_SCALE, state) | (MEM_W(FIELD_Y_SCALE, field) & ~SCALE_MASK);
    } else {
        MEM_W(VIDEO_STATE_Y_SCALE, state) = MEM_W(FIELD_Y_SCALE, field);
    }

    uint32_t vertical_start = 0;
    if (!aero_japan) {
        const uint32_t offset = GLOBAL_W(VI_LINE_OFFSET);
        vertical_start = MEM_W(FIELD_VERTICAL_START, field) - (offset << 16) + offset;
    }
    int32_t horizontal_start = MEM_W(MODE_HORIZONTAL_START, mode);
    if (MEM_HU(VIDEO_STATE_FLAGS, state) & VIDEO_FLAG_BLACK) horizontal_start = 0;
    if (MEM_HU(VIDEO_STATE_FLAGS, state) & VIDEO_FLAG_REPEAT_LINE) {
        MEM_W(VIDEO_STATE_Y_SCALE, state) = 0;
        origin = (uint32_t)physical_address(rdram, ctx, MEM_W(VIDEO_STATE_FRAMEBUFFER, state));
    }
    if (MEM_HU(VIDEO_STATE_FLAGS, state) & VIDEO_FLAG_FADE) {
        const gpr framebuffer = MEM_W(VIDEO_STATE_FRAMEBUFFER, state);
        MEM_W(VIDEO_STATE_Y_SCALE, state) = (MEM_HU(VIDEO_STATE_Y_OFFSET, state) << Y_OFFSET_SHIFT) & Y_OFFSET_MASK;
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
    set_video_register(rdram, VI_X_SCALE, MEM_W(VIDEO_STATE_X_SCALE, state));
    set_video_register(rdram, VI_Y_SCALE, MEM_W(VIDEO_STATE_Y_SCALE, state));
    set_video_register(rdram, VI_CONTROL, MEM_W(VIDEO_STATE_CONTROL, state));

    const gpr finished = GLOBAL_W(VI_CURRENT_STATE);
    GLOBAL_W(VI_NEXT_STATE) = (int32_t)finished;
    GLOBAL_W(VI_CURRENT_STATE) = (int32_t)state;
    for (int32_t offset = 0; offset < VIDEO_STATE_SIZE; offset += WORD_SIZE) {
        MEM_W(offset, finished) = MEM_W(offset, state);
    }
}

void aero_show_next_picture(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x48);
    show_next_picture(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_init_video_state(uint8_t* rdram, recomp_context* ctx) {
    enum { SAFE_LINE = 11, STATES_SIZE = 2 * VIDEO_STATE_SIZE };
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr current = VI_STATES;
    const gpr next = ADD32(VI_STATES, VIDEO_STATE_SIZE);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_clear_memory), current, STATES_SIZE, ctx->r6, ctx->r7);
    GLOBAL_W(VI_CURRENT_STATE) = (int32_t)current;
    GLOBAL_W(VI_NEXT_STATE) = (int32_t)next;
    MEM_H(VIDEO_STATE_RETRACES, next) = 1;
    MEM_H(VIDEO_STATE_RETRACES, current) = 1;
    if (!aero_japan) {
        MEM_W(VIDEO_STATE_FRAMEBUFFER, next) = (int32_t)RDRAM_SEGMENT;
        MEM_W(VIDEO_STATE_FRAMEBUFFER, current) = (int32_t)RDRAM_SEGMENT;
    }
    const int32_t tv_type = GLOBAL_W(TV_TYPE);
    const gpr mode = tv_type == TV_PAL ? VI_PAL_MODE : tv_type == TV_MPAL ? VI_MPAL_MODE : VI_NTSC_MODE;
    MEM_W(VIDEO_STATE_MODE, next) = (int32_t)mode;
    if (aero_japan) GLOBAL_W(VIDEO_CLOCK) = video_clock_for(tv_type);
    MEM_H(VIDEO_STATE_FLAGS, next) = VIDEO_FLAG_BLACK;
    MEM_W(VIDEO_STATE_CONTROL, next) = MEM_W(MODE_CONTROL, mode);
    while ((uint32_t)MEM_W(VI_CURRENT_LINE, VI_REGISTERS) >= SAFE_LINE) {}
    set_video_register(rdram, VI_CONTROL, 0);
    aero_show_next_picture(rdram, ctx);
    ctx->r29 = caller_stack;
}

static void reload_retrace_countdown(uint8_t* rdram, gpr state) {
    GLOBAL_H(VI_RETRACES_LEFT) = MEM_H(VIDEO_STATE_RETRACES, state);
}

static void count_retrace(uint8_t* rdram, recomp_context* ctx) {
    const uint16_t retraces_left = GLOBAL_HU(VI_RETRACES_LEFT) - 1;
    GLOBAL_H(VI_RETRACES_LEFT) = (int16_t)retraces_left;
    if (retraces_left == 0) {
        const gpr state = GLOBAL_W(VI_CURRENT_STATE);
        const gpr queue = MEM_W(VIDEO_STATE_QUEUE, state);
        if (queue != 0) {
            aero_guest_call(rdram, ctx, AERO_ENTRY(osSendMesg), queue, MEM_W(VIDEO_STATE_MESSAGE, state),
                            OS_MESG_NOBLOCK, ctx->r7);
        }
        reload_retrace_countdown(rdram, state);
    }
    GLOBAL_W(VI_RETRACE_COUNT) = GLOBAL_W(VI_RETRACE_COUNT) + 1;
}

static void advance_system_time(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t previous = GLOBAL_W(LAST_COUNT);
    LOOKUP_FUNC(AERO_ENTRY(osGetCount))(rdram, ctx);
    GLOBAL_W(LAST_COUNT) = (int32_t)ctx->r2;
    const uint32_t elapsed = (uint32_t)ctx->r2 - previous;
    const uint32_t low = MEM_W(U64_LOW, SYSTEM_TIME);
    const uint32_t sum = low + elapsed;
    GLOBAL_W(SYSTEM_TIME) = GLOBAL_W(SYSTEM_TIME) + (sum < low);
    MEM_W(U64_LOW, SYSTEM_TIME) = (int32_t)sum;
}

void aero_run_video_manager(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x38, MESSAGE = 0x2C };
    const gpr manager = ctx->r4;
    aero_guest_enter(ctx, FRAME);
    const gpr message = ADD32(ctx->r29, MESSAGE);
    POINTEE_W(message) = 0;
    reload_retrace_countdown(rdram, GLOBAL_W(VI_CURRENT_STATE));
    if (GLOBAL_H(VI_RETRACES_LEFT) == 0) GLOBAL_H(VI_RETRACES_LEFT) = 1;
    for (;;) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(osRecvMesg), MEM_W(MANAGER_EVENT_QUEUE, manager), message, OS_MESG_BLOCK,
                        ctx->r7);
        const uint16_t event = MEM_HU(REQUEST_TYPE, POINTEE_W(message));
        if (event == REQUEST_VERTICAL_RETRACE) {
            aero_show_next_picture(rdram, ctx);
            count_retrace(rdram, ctx);
            advance_system_time(rdram, ctx);
        } else if (event == REQUEST_COUNTER) {
            LOOKUP_FUNC(AERO_ENTRY(aero_run_timers))(rdram, ctx);
        }
    }
}

#include "aero_display_list.h"
#include "aero_guest_math.h"
#include "sdk/sdk_kernel.h"

extern void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
extern void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);
extern void osViSetSpecialFeatures_recomp(uint8_t* rdram, recomp_context* ctx);

enum {
    FRAME_COUNT = 2,

    FRAMEBUFFER_COUNT = 3,
    FRAMEBUFFER_SIZE = 0x25800,
    SEGMENT_COUNT = 16,
    SEGMENT_COMMON_ASSETS = 1,
    SEGMENT_VIEWPORTS = 2,
    SEGMENT_FRAMEBUFFER = 3,
    SEGMENT_SCENE_OVERLAY = 4,
    CLEAR_COLOR_WORD = 0x00010001,
    UCODE_LINE = 6,
    UCODE_F3DEX = 7,
};

#define F3DEX_LINE_CODE RSP_BOOT_CODE_END
#define KSEG0_TO_PHYSICAL (1u << 31)

static uint32_t physical_address(uint8_t* rdram, recomp_context* ctx, gpr address) {
    ctx->r4 = address;
    osVirtualToPhysical_recomp(rdram, ctx);
    return (uint32_t)ctx->r2;
}

static void set_segment(uint8_t* rdram, recomp_context* ctx, int32_t segment, uint32_t address) {
    ctx->r4 = segment;
    ctx->r5 = (gpr)(int32_t)address;
    AERO_CALL(aero_set_segment);
}

void aero_init_render_frames(uint8_t* rdram, recomp_context* ctx) {
    enum { STACK_SIZE = 0x18, VI_FEATURES = 0x5A };
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -STACK_SIZE);
    for (int32_t i = 0; i < FRAME_COUNT; ++i) {
        MEM_H(FRAME_MESSAGE, ADD32(RENDER_FRAMES, i * RENDER_FRAME_RECORD_SIZE)) = MESSAGE_TASK_DONE;
    }
    MEM_W(RENDER_VI_FEATURES, RENDER_STATE) = VI_FEATURES;
    ctx->r4 = VI_FEATURES;
    osViSetSpecialFeatures_recomp(rdram, ctx);
    ctx->r29 = caller_stack;
}

static void render_frame(uint8_t* rdram, recomp_context* ctx) {
    const gpr frame = ADD32(RENDER_FRAMES, (int32_t)((uint32_t)GLOBAL_W(FRAME_INDEX) * RENDER_FRAME_RECORD_SIZE));
    MEM_W(FRAME_FRAMEBUFFER, frame) = (int32_t)((uint32_t)FRAMEBUFFERS +
        (uint32_t)GLOBAL_W(FRAMEBUFFER_INDEX) * FRAMEBUFFER_SIZE);

    set_segment(rdram, ctx, SEGMENT_COMMON_ASSETS, physical_address(rdram, ctx, GLOBAL_W(SEGMENT_SOURCE_1)));
    set_segment(rdram, ctx, SEGMENT_VIEWPORTS, physical_address(rdram, ctx, ADD32(frame, FRAME_VIEWPORTS)));
    set_segment(rdram, ctx, SEGMENT_FRAMEBUFFER, (uint32_t)MEM_W(FRAME_FRAMEBUFFER, frame) + KSEG0_TO_PHYSICAL);
    set_segment(rdram, ctx, SEGMENT_SCENE_OVERLAY, physical_address(rdram, ctx, GLOBAL_W(SEGMENT_SOURCE_4)));

    ctx->r4 = frame;
    AERO_CALL(aero_build_frame_display_list);
    ctx->r5 = ctx->r2;
    ctx->r4 = frame;
    ctx->r6 = UCODE_F3DEX;
    AERO_CALL(aero_submit_graphics_task);

    GLOBAL_W(FRAME_INDEX) = (GLOBAL_W(FRAME_INDEX) + 1) & 1;
    GLOBAL_W(FRAMES_IN_FLIGHT) = (int32_t)((uint32_t)GLOBAL_W(FRAMES_IN_FLIGHT) + 1);
    const int32_t framebuffer = GLOBAL_W(FRAMEBUFFER_INDEX);
    GLOBAL_W(FRAMEBUFFER_LAST) = framebuffer;
    GLOBAL_W(FRAMEBUFFER_INDEX) = (framebuffer + 1) % FRAMEBUFFER_COUNT;
}

void aero_render_game_frame(uint8_t* rdram, recomp_context* ctx) {
    enum { STACK_SIZE = 0x20 };
    if (GLOBAL_W(RENDER_ENABLED) == 0) return;
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -STACK_SIZE);
    if (GLOBAL_W(FRAMES_READY) == 0) {
        AERO_CALL(aero_init_render_frames);
        GLOBAL_W(FRAMES_READY) = 1;
    }
    if ((uint32_t)GLOBAL_W(FRAMES_IN_FLIGHT) < FRAME_COUNT) {
        render_frame(rdram, ctx);
    }
    GLOBAL_W(FRAME_TICKS) = (int32_t)((uint32_t)GLOBAL_W(FRAME_TICKS) + 1);
    ctx->r29 = caller_stack;
}

static void clear_buffers(uint8_t* rdram, recomp_context* ctx, gpr frame) {
    ctx->r4 = frame;
    ctx->r5 = DISPLAY_LIST_HOLDER;
    ctx->r6 = CLEAR_COLOR_WORD;
    AERO_CALL(aero_clear_frame_buffers);
}

static void run_pak_menu(uint8_t* rdram, recomp_context* ctx) {
    ctx->r4 = SCHEDULER;
    ctx->r5 = SCHEDULER_CLIENT;
    AERO_CALL(aero_remove_scheduler_client);
    ctx->r4 = DISPLAY_LIST_HOLDER;
    ctx->r5 = PAK_MENU_STATE;
    ctx->r6 = 0;
    AERO_CALL(aero_run_pak_menu);
    ctx->r4 = SCHEDULER;
    ctx->r5 = SCHEDULER_CLIENT;
    ctx->r6 = FRAME_QUEUE;
    AERO_CALL(aero_add_scheduler_client);
}

static void run_save_scene(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_BU(SAVE_CHECKED) != 0) {
        AERO_CALL(aero_run_save_scene);
        return;
    }
    ctx->r4 = DISPLAY_LIST_HOLDER;
    AERO_CALL(aero_check_save);
    if (ctx->r2 == 0) {
        GLOBAL_B(SAVE_CHECKED) = 1;
        GLOBAL_W(SCENE_REQUESTED) = 0;
    }
}

static void draw_scene(uint8_t* rdram, recomp_context* ctx, gpr frame) {
    switch (GLOBAL_W(SCENE_CURRENT)) {
        case SCENE_BOOT:
            clear_buffers(rdram, ctx, frame);
            AERO_CALL(aero_draw_scene_0);
            break;
        case SCENE_SEQUENCE:
            ctx->r4 = frame;
            AERO_CALL(aero_draw_scene_2);
            break;
        case SCENE_TITLE:
            clear_buffers(rdram, ctx, frame);
            AERO_CALL(aero_draw_scene_3);
            break;
        case SCENE_MAIN_MENU:
            clear_buffers(rdram, ctx, frame);
            AERO_CALL(aero_draw_scene_4);
            break;
        case SCENE_RACE:
            ctx->r4 = frame;
            AERO_CALL(aero_draw_hud_layers);
            break;
        case SCENE_AFTER_RACE:
            clear_buffers(rdram, ctx, frame);
            AERO_CALL(aero_draw_scene_6);
            break;
        case SCENE_PAK_MENU:
            clear_buffers(rdram, ctx, frame);
            run_pak_menu(rdram, ctx);
            break;
        case SCENE_TRIAL_MENU:
            clear_buffers(rdram, ctx, frame);
            ctx->r4 = DISPLAY_LIST_HOLDER;
            ctx->r5 = MATRIX_CURSOR;
            ctx->r6 = LIGHT_TABLE;
            AERO_CALL(aero_run_after_trial_scene);
            break;
        case SCENE_SAVE:
            clear_buffers(rdram, ctx, frame);
            run_save_scene(rdram, ctx);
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
    GLOBAL_W(LIGHT_TABLE) = (int32_t)ADD32(frame, FRAME_LIGHTS);
    GLOBAL_W(MATRIX_CURSOR) = (int32_t)ADD32(frame, FRAME_MATRICES);
    GLOBAL_W(PROJECTION_CURSOR) = (int32_t)ADD32(frame, FRAME_PROJECTIONS);
    GLOBAL_W(DISPLAY_LIST_HOLDER) = (int32_t)start;
    ctx->r4 = DISPLAY_LIST_HOLDER;
    AERO_CALL(aero_begin_display_list);
    draw_scene(rdram, ctx, frame);
    ctx->r4 = DISPLAY_LIST_HOLDER;
    AERO_CALL(aero_end_display_list);
    AERO_CALL(aero_write_back_data_cache);
    ctx->r2 = (gpr)(int64_t)((int32_t)SUB32(GLOBAL_W(DISPLAY_LIST_HOLDER), start) >> 3);
    ctx->r29 = caller_stack;
}

void aero_submit_graphics_task(uint8_t* rdram, recomp_context* ctx) {
    enum {
        STACK_SIZE = 0x18,
        SCHEDULER_FLAGS = RCP_NEEDS_BOTH | RCP_FLAG_LAST_TASK | RCP_FLAG_SWAP_BUFFER | 0x80,
        BOOT_SIZE = 0xD0, UCODE_SIZE = 0x1000, UCODE_DATA_SIZE = 0x800, DRAM_STACK_SIZE = 0x400, YIELD_SIZE = 0xC00,
    };
    const gpr caller_stack = ctx->r29;
    const gpr task = ctx->r4;
    const uint32_t commands = (uint32_t)ctx->r5;
    const int32_t ucode = (int32_t)ctx->r6;
    ctx->r29 = ADD32(caller_stack, -STACK_SIZE);

    MEM_W(RCP_TASK_LIST + TASK_TYPE, task) = TASK_GRAPHICS;
    MEM_W(RCP_TASK_LIST + TASK_FLAGS, task) = 0;
    MEM_W(RCP_TASK_LIST + TASK_BOOT, task) = (int32_t)RSP_BOOT_CODE;
    MEM_W(RCP_TASK_LIST + TASK_BOOT_SIZE, task) = BOOT_SIZE;
    if (ucode == UCODE_LINE || ucode == UCODE_F3DEX) {
        MEM_W(RCP_TASK_LIST + TASK_CODE, task) = (int32_t)(ucode == UCODE_LINE ? F3DEX_LINE_CODE
                                                                : F3DEX_CODE);
        MEM_W(RCP_TASK_LIST + TASK_CODE_DATA, task) = (int32_t)(ucode == UCODE_LINE ? F3DEX_LINE_DATA
                                                               : F3DEX_DATA);
        MEM_W(RCP_TASK_LIST + TASK_OUTPUT_BUFFER, task) = (int32_t)GRAPHICS_OUTPUT_BUFFER;
        MEM_W(RCP_TASK_LIST + TASK_OUTPUT_BUFFER_SIZE, task) = (int32_t)GRAPHICS_OUTPUT_BUFFER_END;
    }
    MEM_W(RCP_TASK_LIST + TASK_CODE_SIZE, task) = UCODE_SIZE;
    MEM_W(RCP_TASK_LIST + TASK_CODE_DATA_SIZE, task) = UCODE_DATA_SIZE;
    MEM_W(RCP_TASK_LIST + TASK_DRAM_STACK, task) = (int32_t)GRAPHICS_DRAM_STACK;
    MEM_W(RCP_TASK_LIST + TASK_DRAM_STACK_SIZE, task) = DRAM_STACK_SIZE;
    MEM_W(RCP_TASK_LIST + TASK_DATA, task) = (int32_t)ADD32(task, FRAME_DISPLAY_LIST);
    MEM_W(RCP_TASK_LIST + TASK_DATA_SIZE, task) = (int32_t)(commands * DISPLAY_COMMAND_SIZE);
    MEM_W(RCP_TASK_LIST + TASK_YIELD_DATA, task) = (int32_t)GRAPHICS_YIELD_BUFFER;
    MEM_W(RCP_TASK_LIST + TASK_YIELD_DATA_SIZE, task) = YIELD_SIZE;
    MEM_W(RCP_TASK_NEXT, task) = 0;
    MEM_W(RCP_TASK_FLAGS, task) = SCHEDULER_FLAGS;
    MEM_W(RCP_TASK_REPLY_QUEUE, task) = (int32_t)FRAME_QUEUE;
    MEM_W(RCP_TASK_REPLY_MESSAGE, task) = (int32_t)ADD32(task, FRAME_MESSAGE);
    MEM_W(RCP_TASK_FRAMEBUFFER, task) = MEM_W(FRAME_FRAMEBUFFER, task);

    ctx->r4 = GLOBAL_W(SCHEDULER_QUEUE);
    ctx->r5 = task;
    ctx->r6 = 1;
    osSendMesg_recomp(rdram, ctx);
    ctx->r29 = caller_stack;
}

static gpr framebuffer_address(int32_t index) {
    return ADD32(FRAMEBUFFERS, (int32_t)((uint32_t)index * FRAMEBUFFER_SIZE));
}

void aero_next_framebuffer(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = framebuffer_address(GLOBAL_W(FRAMEBUFFER_INDEX));
}

void aero_last_framebuffer(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = framebuffer_address(GLOBAL_W(FRAMEBUFFER_LAST));
}

static void handle_frame_message(uint8_t* rdram, recomp_context* ctx, int32_t type) {
    switch (type) {
        case MESSAGE_TASK_DONE:
            GLOBAL_W(FRAMES_IN_FLIGHT) = (int32_t)((uint32_t)GLOBAL_W(FRAMES_IN_FLIGHT) - 1);
            break;
        case MESSAGE_CONTROLLERS:
            AERO_CALL(aero_read_controllers);
            GLOBAL_W(PADS_PENDING) = 0;
            break;
        case MESSAGE_RESET:
            GLOBAL_W(FRAMES_IN_FLIGHT) = (int32_t)((uint32_t)GLOBAL_W(FRAMES_IN_FLIGHT) + 2);
            aero_guest_call(rdram, ctx, AERO_ENTRY(osViBlack), 1, 0, 0, 0);
            GLOBAL_W(FRAME_CLOCK) = 0;
            break;
        default:
            break;
    }
}

void aero_finish_render_frames(uint8_t* rdram, recomp_context* ctx) {
    enum { STACK_SIZE = 0x48, MESSAGE = 0x44, NO_BLOCK = 0, BLOCK = 1, QUEUE_EMPTY = -1 };
    const gpr queue = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, STACK_SIZE);
    const gpr message = ADD32(ctx->r29, MESSAGE);
    POINTEE_W(message) = 0;
    while (GLOBAL_W(FRAMES_IN_FLIGHT) != 0) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(osRecvMesg), queue, message, BLOCK, 0);
        handle_frame_message(rdram, ctx, POINTEE_H(POINTEE_W(message)));
    }
    while ((int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(osRecvMesg), queue, message, NO_BLOCK, 0) != QUEUE_EMPTY) {
    }
    ctx->r29 = caller_stack;
}

typedef struct {
    uint32_t color;
    uint32_t lower_right;
    uint32_t upper_left;
} FillArea;

#define FARTHEST_DEPTH_PAIR 0xFFFCFFFCu
#define FILL_AREA(left, top, right, bottom) \
    GFX_FILL_RECTANGLE | (right) << 14 | (bottom) << 2, (left) << 14 | (top) << 2

static gpr fill_area(uint8_t* rdram, recomp_context* ctx, gpr command, gpr image, FillArea area) {
    command = aero_guest_write_command(rdram, command, GFX_PIPE_SYNC, 0);
    POINTEE_W(command) = (int32_t)(GFX_SET_COLOR_IMAGE | IMAGE_RGBA16 | IMAGE_WIDTH(320));
    const gpr next = ADD32(command, DISPLAY_COMMAND_SIZE);
    MEM_W(DISPLAY_COMMAND_ARGUMENT, command) = (int32_t)physical_address(rdram, ctx, image);
    command = aero_guest_write_command(rdram, next, GFX_SET_FILL_COLOR, area.color);
    return aero_guest_write_command(rdram, command, area.lower_right, area.upper_left);
}

static gpr fill_buffer(uint8_t* rdram, recomp_context* ctx, gpr command, gpr image, uint32_t fill) {
    return fill_area(rdram, ctx, command, image, (FillArea){fill, FILL_AREA(0, 0, 319, 239)});
}

static gpr begin_fill(uint8_t* rdram, gpr command) {
    command = aero_guest_write_command(rdram, command, GFX_PIPE_SYNC, 0);
    command = aero_guest_write_command(rdram, command, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_FILL);
    return aero_guest_write_command(rdram, command, GFX_SET_RENDER_MODE, 0);
}

void aero_clear_frame_buffers(uint8_t* rdram, recomp_context* ctx) {
    enum { STACK_SIZE = 0x40 };
    const gpr caller_stack = ctx->r29;
    const gpr frame = ctx->r4;
    const gpr holder = ctx->r5;
    const uint32_t fill = (uint32_t)ctx->r6;
    ctx->r29 = ADD32(caller_stack, -STACK_SIZE);
    gpr command = begin_fill(rdram, POINTEE_W(holder));
    command = fill_buffer(rdram, ctx, command, DEPTH_BUFFER, FARTHEST_DEPTH_PAIR);
    command = fill_buffer(rdram, ctx, command, MEM_W(FRAME_FRAMEBUFFER, frame), fill);
    POINTEE_W(holder) = (int32_t)command;
    ctx->r29 = caller_stack;
}

void aero_clear_split_frame_buffers(uint8_t* rdram, recomp_context* ctx) {
    enum { STACK_SIZE = 0x78, DIVIDER_COLOR = 0xCE73CE73 };
    static const FillArea areas[] = {
        {CLEAR_COLOR_WORD, FILL_AREA(0, 0, 319, 99)},
        {DIVIDER_COLOR, FILL_AREA(0, 100, 319, 209)},
        {CLEAR_COLOR_WORD, FILL_AREA(0, 210, 319, 239)},
    };
    const gpr frame = ctx->r4;
    const gpr holder = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, STACK_SIZE);
    gpr command = begin_fill(rdram, POINTEE_W(holder));
    command = fill_buffer(rdram, ctx, command, DEPTH_BUFFER, FARTHEST_DEPTH_PAIR);
    for (uint32_t i = 0; i < sizeof(areas) / sizeof(areas[0]); ++i) {
        command = fill_area(rdram, ctx, command, MEM_W(FRAME_FRAMEBUFFER, frame), areas[i]);
    }
    POINTEE_W(holder) = (int32_t)command;
    ctx->r29 = caller_stack;
}

static void draw_scene_callback(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr matrices, gpr lights) {
    enum { STACK_SIZE = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, STACK_SIZE);
    aero_guest_call(rdram, ctx, function, DISPLAY_LIST_HOLDER, matrices, lights, 0);
    ctx->r29 = caller_stack;
}

void aero_draw_scene_0(uint8_t* rdram, recomp_context* ctx) {
    draw_scene_callback(rdram, ctx, AERO_ENTRY(aero_run_boot_screens), 0, 0);
}

void aero_draw_scene_2(uint8_t* rdram, recomp_context* ctx) {
    enum { STACK_SIZE = 0x18, LEFT = 16, TOP = 8, RIGHT = 303, BOTTOM = 231 };
    const gpr frame = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, STACK_SIZE);
    clear_buffers(rdram, ctx, frame);
    aero_guest_emit(rdram, DISPLAY_LIST_HOLDER, GFX_SET_SCISSOR | aero_rectangle_corner(LEFT, TOP),
                    aero_rectangle_corner(RIGHT, BOTTOM));
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_draw_sequence), frame, DISPLAY_LIST_HOLDER, MATRIX_CURSOR,
                    LIGHT_TABLE);
    ctx->r29 = caller_stack;
}

void aero_draw_scene_3(uint8_t* rdram, recomp_context* ctx) {
    draw_scene_callback(rdram, ctx, AERO_ENTRY(aero_run_title_screen), 0, 0);
}

void aero_draw_scene_4(uint8_t* rdram, recomp_context* ctx) {
    draw_scene_callback(rdram, ctx, AERO_ENTRY(aero_run_main_menu), MATRIX_CURSOR, LIGHT_TABLE);
}

void aero_draw_scene_6(uint8_t* rdram, recomp_context* ctx) {
    draw_scene_callback(rdram, ctx, AERO_ENTRY(aero_run_results_screen), MATRIX_CURSOR, LIGHT_TABLE);
}

void aero_emit_view_projection(uint8_t* rdram, recomp_context* ctx) {
    enum {
        STACK_SIZE = 0x108, STACK_ARGUMENTS = 0x10,
        COMBINED = 0x40, VIEW = 0x80, PROJECTION = 0xC0, PERSPECTIVE_NORM = 0x102,
        PERSPECTIVE_STACK_ARGUMENTS = 3, LOOK_AT_STACK_ARGUMENTS = 6,
    };
    const gpr holder = ctx->r4;
    const gpr matrix = ctx->r5;
    const gpr camera = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, STACK_SIZE);
    const gpr stack = ctx->r29;
    const gpr combined = ADD32(stack, COMBINED);
    const gpr view = ADD32(stack, VIEW);
    const gpr projection = ADD32(stack, PROJECTION);

    for (int32_t i = 0; i < PERSPECTIVE_STACK_ARGUMENTS; ++i) {
        MEM_W(STACK_ARGUMENTS + i * WORD_SIZE, stack) = MEM_W(SCENE_CAMERA_NEAR + i * WORD_SIZE, camera);
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(guPerspectiveF), projection,
                    ADD32(stack, PERSPECTIVE_NORM), MEM_W(SCENE_CAMERA_FIELD_OF_VIEW, camera),
                    MEM_W(SCENE_CAMERA_ASPECT, camera));
    for (int32_t i = 0; i < LOOK_AT_STACK_ARGUMENTS; ++i) {
        MEM_W(STACK_ARGUMENTS + i * WORD_SIZE, stack) = MEM_W(SCENE_CAMERA_TARGET + i * WORD_SIZE, camera);
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_look_at), view, MEM_W(SCENE_CAMERA_EYE + VECTOR_X, camera),
                    MEM_W(SCENE_CAMERA_EYE + VECTOR_Y, camera), MEM_W(SCENE_CAMERA_EYE + VECTOR_Z, camera));
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_multiply), view, projection, combined, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_to_fixed), combined, matrix, 0, 0);

    gpr command = POINTEE_W(holder);
    command = aero_guest_write_command(rdram, command, GFX_SET_PERSPECTIVE_SCALE, MEM_HU(PERSPECTIVE_NORM, stack));
    POINTEE_W(holder) = (int32_t)aero_guest_write_command(rdram, command, GFX_LOAD_PROJECTION_MATRIX, (uint32_t)matrix);
    ctx->r29 = caller_stack;
}

void aero_set_segment(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t segment = (uint32_t)ctx->r4;
    if (segment != 0 && segment < SEGMENT_COUNT) {
        ELEMENT_W(SEGMENT_TABLE, segment) = (int32_t)ctx->r5;
    }
}

void aero_begin_display_list(uint8_t* rdram, recomp_context* ctx) {
    enum { STACK_SIZE = 0x40 };
    const gpr caller_stack = ctx->r29;
    const gpr holder = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -STACK_SIZE);
    gpr command = POINTEE_W(holder);
    command = aero_guest_write_command(rdram, command, GFX_SET_SEGMENT, 0);
    for (uint32_t segment = 1; segment < SEGMENT_COUNT; ++segment) {
        command = aero_guest_write_command(rdram, command, GFX_SET_SEGMENT | SEGMENT_SLOT(segment),
                                           (uint32_t)ELEMENT_W(SEGMENT_TABLE, segment));
    }
    if (GLOBAL_W(RSP_RESET_PENDING) != 0) {
        command = aero_guest_write_command(rdram, command, GFX_CALL_LIST, (uint32_t)RESET_RDP_LIST);
        GLOBAL_W(RSP_RESET_PENDING) = 0;
    }
    command = aero_guest_write_command(rdram, command, GFX_CALL_LIST, (uint32_t)SET_RSP_DEFAULTS_LIST);
    command = aero_guest_write_command(rdram, command, GFX_CALL_LIST, (uint32_t)SET_RDP_DEFAULTS_LIST);
    command = aero_guest_write_command(rdram, command, GFX_SET_SCISSOR, aero_rectangle_corner(320, 240));
    POINTEE_W(command) = (int32_t)GFX_SET_DEPTH_IMAGE;
    MEM_W(DISPLAY_COMMAND_ARGUMENT, command) = (int32_t)physical_address(rdram, ctx, DEPTH_BUFFER);
    command = aero_guest_write_command(rdram, ADD32(command, DISPLAY_COMMAND_SIZE), GFX_SET_PIPELINE_MODE, 0);
    POINTEE_W(holder) = (int32_t)command;
    ctx->r29 = caller_stack;
}

void aero_end_display_list(uint8_t* rdram, recomp_context* ctx) {
    const gpr holder = ctx->r4;
    gpr command = POINTEE_W(holder);
    command = aero_guest_write_command(rdram, command, GFX_FULL_SYNC, 0);
    POINTEE_W(holder) = (int32_t)aero_guest_write_command(rdram, command, GFX_END_LIST, 0);
}

void aero_emit_clip_ratio(uint8_t* rdram, recomp_context* ctx) {
    const gpr holder = ctx->r4;
    const uint32_t ratio = (uint32_t)ctx->r5;
    if (ratio < 1 || ratio > 6) return;
    gpr command = POINTEE_W(holder);
    command = aero_guest_write_command(rdram, command, GFX_SET_CLIP_LEFT, ratio);
    command = aero_guest_write_command(rdram, command, GFX_SET_CLIP_TOP, ratio);
    command = aero_guest_write_command(rdram, command, GFX_SET_CLIP_RIGHT, 0x10000u - ratio);
    POINTEE_W(holder) = (int32_t)aero_guest_write_command(rdram, command, GFX_SET_CLIP_BOTTOM, 0x10000u - ratio);
}

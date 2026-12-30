#include "aero_audio_commands.h"
#include "aero_audio_library.h"
#include "sdk/sdk_kernel.h"

enum {
    COMMAND_LIST_COUNT = 2,
    AUDIO_FRAME_RECORD_COUNT = 3,
    SAMPLE_BATCH = 16,
    SAMPLE_BATCH_MASK = 0xFFF0,
    EXTRA_SAMPLES = 0x60,
    AUDIO_THREAD_ID = 3,
    AUDIO_THREAD_STACK_SIZE = 0x2000,
    FIELDS_PER_SECOND = 60,
    QUEUE_LENGTH = 10,
    DMA_QUEUE_LENGTH = 20,

    FRAME_SAMPLES = 0x00,
    FRAME_SAMPLE_COUNT = 0x04,
    FRAME_TASK = 0x08,
    FRAME_DONE_MESSAGE = 0x60,
    FRAME_DONE_FRAME = 0x64,
    FRAME_RECORD_SIZE = 0x80,

    RSP_DATA_SIZE = 0x800,

    MESSAGE_TYPE = 0x00,
    MESSAGE_FRAME = 0x04,
    MESSAGE_QUIT = 10,

    CACHE_OPEN = 0x00,
    CACHE_USED = 0x04,
    CACHE_FREE = 0x08,

    BUFFER_NEXT = 0x00,
    BUFFER_PREVIOUS = 0x04,
    BUFFER_ROM_ADDRESS = 0x08,
    BUFFER_LAST_FRAME = 0x0C,
    BUFFER_DATA = 0x10,
    BUFFER_RECORD_SIZE = 0x14,
    BUFFER_SIZE = 0x800,
    BUFFER_COUNT = 40,
    BUFFER_FRAMES_KEPT = 5,
    DMA_REQUEST_SIZE = 0x18,
    DMA_HIGH_PRIORITY = 1,
    DMA_READ = 0,
};

static gpr physical_address(uint8_t* rdram, recomp_context* ctx, gpr address) {
    return aero_guest_result(rdram, ctx, AERO_ENTRY(osVirtualToPhysical), address, 0, 0, 0);
}

static uint32_t samples_queued(uint8_t* rdram, recomp_context* ctx) {
    return (uint32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(osAiGetLength), 0, 0, 0, 0) / STEREO_SAMPLE_BYTES;
}

static void set_frame_sizes(uint8_t* rdram, uint32_t frames_per_field, int32_t output_rate) {
    const float exact = aero_u32_to_float(frames_per_field) * (float)output_rate / (float)FIELDS_PER_SECOND;
    uint32_t samples = (uint32_t)aero_float_to_integer(exact);
    if (aero_u32_to_float(samples) < exact) ++samples;
    if (samples % SAMPLE_BATCH != 0) samples = samples / SAMPLE_BATCH * SAMPLE_BATCH + SAMPLE_BATCH;
    GLOBAL_W(SAMPLES_PER_FRAME) = (int32_t)samples;
    GLOBAL_W(SAMPLES_MINIMUM) = (int32_t)(samples - SAMPLE_BATCH);
    GLOBAL_W(SAMPLES_MAXIMUM) = (int32_t)(samples + EXTRA_SAMPLES);
}

static void create_dma_buffers(uint8_t* rdram, recomp_context* ctx, gpr config) {
    MEM_W(BUFFER_PREVIOUS, DMA_BUFFERS) = 0;
    MEM_W(BUFFER_NEXT, DMA_BUFFERS) = 0;
    for (int32_t i = 0; i < BUFFER_COUNT; ++i) {
        const gpr buffer = ADD32(DMA_BUFFERS, i * BUFFER_RECORD_SIZE);
        if (i + 1 < BUFFER_COUNT) {
            aero_guest_call(rdram, ctx, AERO_ENTRY(aero_insert_audio_node), ADD32(buffer, BUFFER_RECORD_SIZE), buffer,
                            0, 0);
        }
        MEM_W(BUFFER_DATA, buffer) = (int32_t)aero_audio_allocate(rdram, ctx, MEM_W(SYNTH_CONFIG_HEAP, config),
                                                                  1, BUFFER_SIZE);
    }
}

static void create_command_lists(uint8_t* rdram, recomp_context* ctx, gpr config, gpr settings) {
    for (int32_t i = 0; i < COMMAND_LIST_COUNT; ++i) {
        const int32_t size = (int32_t)((uint32_t)MEM_W(AUDIO_SETTINGS_COMMAND_CAPACITY, settings) * AUDIO_COMMAND_SIZE);
        ELEMENT_W(COMMAND_LISTS, i) = (int32_t)aero_audio_allocate(rdram, ctx, MEM_W(SYNTH_CONFIG_HEAP, config),
                                                                   1, size);
    }
    GLOBAL_W(COMMAND_LIST_CAPACITY) = MEM_W(AUDIO_SETTINGS_COMMAND_CAPACITY, settings);
}

static void create_audio_frames(uint8_t* rdram, recomp_context* ctx, gpr config) {
    for (int32_t i = 0; i < AUDIO_FRAME_RECORD_COUNT; ++i) {
        const gpr frame = aero_audio_allocate(rdram, ctx, MEM_W(SYNTH_CONFIG_HEAP, config), 1, FRAME_RECORD_SIZE);
        ELEMENT_W(AUDIO_FRAMES, i) = (int32_t)frame;
        MEM_H(FRAME_DONE_MESSAGE, frame) = MESSAGE_TASK_DONE;
        MEM_W(FRAME_DONE_FRAME, frame) = (int32_t)frame;
        const int32_t size = (int32_t)((uint32_t)GLOBAL_W(SAMPLES_MAXIMUM) * STEREO_SAMPLE_BYTES);
        const gpr samples = aero_audio_allocate(rdram, ctx, MEM_W(SYNTH_CONFIG_HEAP, config), 1, size);
        MEM_W(FRAME_SAMPLES, ELEMENT_W(AUDIO_FRAMES, i)) = (int32_t)samples;
    }
}

void aero_start_audio_manager(uint8_t* rdram, recomp_context* ctx, gpr config, gpr priority, gpr settings) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x38);
    MEM_W(SYNTH_CONFIG_DMA_CREATOR, config) = (int32_t)AERO_ENTRY(aero_open_sample_cache);
    const int32_t output_rate = (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(osAiSetFrequency),
                                                           MEM_W(AUDIO_SETTINGS_OUTPUT_RATE, settings), 0, 0, ctx->r7);
    MEM_W(SYNTH_CONFIG_OUTPUT_RATE, config) = output_rate;
    set_frame_sizes(rdram, (uint32_t)MEM_W(AUDIO_SETTINGS_FRAMES_PER_FIELD, settings), output_rate);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_start_synthesizer), AUDIO_GLOBALS, config, 0, 0);
    create_dma_buffers(rdram, ctx, config);
    create_command_lists(rdram, ctx, config, settings);
    create_audio_frames(rdram, ctx, config);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), REPLY_QUEUE, REPLY_MESSAGES, QUEUE_LENGTH, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), AUDIO_QUEUE, AUDIO_MESSAGES, QUEUE_LENGTH, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), AUDIO_MANAGER_DMA_QUEUE, AUDIO_MANAGER_DMA_MESSAGES,
                    DMA_QUEUE_LENGTH, 0);
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = (int32_t)ADD32(AUDIO_THREAD_STACK, AUDIO_THREAD_STACK_SIZE);
    MEM_W(STACK_ARGUMENT(5), ctx->r29) = (int32_t)priority;
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateThread), AUDIO_THREAD, AUDIO_THREAD_ID,
                    (gpr)(int32_t)AERO_ENTRY(aero_run_audio_thread), 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osStartThread), AUDIO_THREAD, 0, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_create_audio_manager(uint8_t* rdram, recomp_context* ctx) {
    aero_start_audio_manager(rdram, ctx, ctx->r4, ctx->r5, ctx->r6);
}

static void drain_dma_messages(uint8_t* rdram, recomp_context* ctx, gpr message) {
    for (uint32_t i = 0; i < (uint32_t)GLOBAL_W(PENDING_DMA_COUNT); ++i) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(osRecvMesg), AUDIO_MANAGER_DMA_QUEUE, message, OS_MESG_NOBLOCK, 0);
    }
}

static void free_dma_buffer(uint8_t* rdram, recomp_context* ctx, gpr buffer, gpr next) {
    if (MEM_W(CACHE_USED, SAMPLE_CACHE) == (int32_t)buffer) MEM_W(CACHE_USED, SAMPLE_CACHE) = (int32_t)next;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_unlink_audio_node), buffer, 0, 0, 0);
    const gpr first_free = MEM_W(CACHE_FREE, SAMPLE_CACHE);
    if (first_free != 0) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_insert_audio_node), buffer, first_free, 0, 0);
        return;
    }
    MEM_W(CACHE_FREE, SAMPLE_CACHE) = (int32_t)buffer;
    MEM_W(BUFFER_NEXT, buffer) = 0;
    MEM_W(BUFFER_PREVIOUS, buffer) = 0;
}

static void release_old_buffers(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x48, MESSAGE = 0x40 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr message = ADD32(ctx->r29, MESSAGE);
    POINTEE_W(message) = 0;
    drain_dma_messages(rdram, ctx, message);
    gpr next;
    for (gpr buffer = MEM_W(CACHE_USED, SAMPLE_CACHE); buffer != 0; buffer = next) {
        next = MEM_W(BUFFER_NEXT, buffer);
        const uint32_t expiry = (uint32_t)MEM_W(BUFFER_LAST_FRAME, buffer) + BUFFER_FRAMES_KEPT;
        if (expiry < (uint32_t)GLOBAL_W(AUDIO_FRAME_COUNT)) free_dma_buffer(rdram, ctx, buffer, next);
    }
    GLOBAL_W(PENDING_DMA_COUNT) = 0;
    GLOBAL_W(AUDIO_FRAME_COUNT) = (int32_t)((uint32_t)GLOBAL_W(AUDIO_FRAME_COUNT) + 1);
    ctx->r29 = caller_stack;
}

void aero_release_sample_buffers(uint8_t* rdram, recomp_context* ctx) {
    release_old_buffers(rdram, ctx);
}

static void write_audio_task(uint8_t* rdram, gpr frame, gpr commands_end) {
    const gpr task = ADD32(frame, FRAME_TASK);
    const gpr commands = ELEMENT_W(COMMAND_LISTS, GLOBAL_W(COMMAND_LIST_INDEX));
    MEM_W(RCP_TASK_NEXT, task) = 0;
    MEM_W(RCP_TASK_REPLY_QUEUE, task) = (int32_t)AUDIO_QUEUE;
    MEM_W(RCP_TASK_REPLY_MESSAGE, task) = (int32_t)ADD32(frame, FRAME_DONE_MESSAGE);
    MEM_W(RCP_TASK_FLAGS, task) = RCP_NEEDS_RSP;
    MEM_W(RCP_TASK_LIST + TASK_DATA, task) = (int32_t)commands;
    MEM_W(RCP_TASK_LIST + TASK_DATA_SIZE, task) = (int32_t)SUB32(commands_end, commands) & -AUDIO_COMMAND_SIZE;
    MEM_W(RCP_TASK_LIST + TASK_TYPE, task) = TASK_AUDIO;
    MEM_W(RCP_TASK_LIST + TASK_BOOT, task) = (int32_t)RSP_BOOT_CODE;
    MEM_W(RCP_TASK_LIST + TASK_BOOT_SIZE, task) = (int32_t)(RSP_BOOT_CODE_END - RSP_BOOT_CODE);
    MEM_W(RCP_TASK_LIST + TASK_FLAGS, task) = TASK_DP_WAIT;
    MEM_W(RCP_TASK_LIST + TASK_CODE, task) = (int32_t)RSP_AUDIO_CODE;
    MEM_W(RCP_TASK_LIST + TASK_CODE_DATA, task) = (int32_t)RSP_AUDIO_DATA;
    MEM_W(RCP_TASK_LIST + TASK_CODE_DATA_SIZE, task) = RSP_DATA_SIZE;
    MEM_W(RCP_TASK_LIST + TASK_YIELD_DATA, task) = 0;
    MEM_W(RCP_TASK_LIST + TASK_YIELD_DATA_SIZE, task) = 0;
}

static int32_t next_frame_samples(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t queued = samples_queued(rdram, ctx);
    const uint32_t wanted = (uint32_t)GLOBAL_W(SAMPLES_PER_FRAME) - queued + EXTRA_SAMPLES;
    const int16_t samples = (int16_t)(wanted & SAMPLE_BATCH_MASK);
    const uint32_t minimum = (uint32_t)GLOBAL_W(SAMPLES_MINIMUM);
    return (uint32_t)(int32_t)samples < minimum ? (int16_t)minimum : samples;
}

static int32_t build_audio_frame(uint8_t* rdram, recomp_context* ctx, gpr frame, gpr previous) {
    enum { FRAME = 0x40, COMMANDS_USED = 0x34 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    release_old_buffers(rdram, ctx);
    const gpr samples = physical_address(rdram, ctx, MEM_W(FRAME_SAMPLES, frame));
    if (previous != 0) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(osAiSetNextBuffer), MEM_W(FRAME_SAMPLES, previous),
                        MEM_H(FRAME_SAMPLE_COUNT, previous) * STEREO_SAMPLE_BYTES, 0, 0);
    }
    const int32_t count = next_frame_samples(rdram, ctx);
    MEM_H(FRAME_SAMPLE_COUNT, frame) = (int16_t)count;
    const gpr commands = ELEMENT_W(COMMAND_LISTS, GLOBAL_W(COMMAND_LIST_INDEX));
    const gpr commands_used = ADD32(ctx->r29, COMMANDS_USED);
    const gpr commands_end =
        aero_guest_result(rdram, ctx, AERO_ENTRY(aero_render_audio), commands, commands_used, samples, count);
    const int32_t submitted = POINTEE_W(commands_used) != 0;
    if (submitted) {
        write_audio_task(rdram, frame, commands_end);
        aero_guest_call(rdram, ctx, AERO_ENTRY(osSendMesg), GLOBAL_W(SCHEDULER_QUEUE), ADD32(frame, FRAME_TASK),
                        OS_MESG_BLOCK, 0);
        GLOBAL_W(COMMAND_LIST_INDEX) = GLOBAL_W(COMMAND_LIST_INDEX) ^ 1;
    }
    ctx->r29 = caller_stack;
    return submitted;
}

void aero_build_audio_frame(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = build_audio_frame(rdram, ctx, ctx->r4, ctx->r5);
}

static void finish_audio_frame(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    samples_queued(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_finish_audio_frame(uint8_t* rdram, recomp_context* ctx) {
    finish_audio_frame(rdram, ctx);
}

static int32_t effect_player_state(uint8_t* rdram, recomp_context* ctx, uint32_t slot) {
    return (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_target_sound_state),
                                      MEM_W(EFFECT_PLAYER, aero_effect_slot(slot)), 0, 0, 0);
}

static void wait_for_effects(uint8_t* rdram, recomp_context* ctx) {
    enum { ALL_STOPPED = (1 << EFFECT_SLOT_COUNT) - 1 };
    int32_t stopped = 0;
    while (stopped != ALL_STOPPED) {
        for (uint32_t i = 0; i < EFFECT_SLOT_COUNT; ++i) {
            if (stopped >> i != 0) continue;
            if (effect_player_state(rdram, ctx, i) == PLAYBACK_STOPPED) stopped |= 1 << i;
        }
    }
}

static void delete_players(uint8_t* rdram, recomp_context* ctx) {
    for (uint32_t i = 0; i < SEQUENCE_SLOT_COUNT; ++i) {
        const gpr player = MEM_W(SEQUENCE_PLAYER, aero_sequence_slot(i));
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_stop_sequence), player, 0, 0, 0);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_delete_sequence_player), player, 0, 0, 0);
    }
    for (uint32_t i = 0; i < EFFECT_SLOT_COUNT; ++i) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_stop_target_sound),
                        MEM_W(EFFECT_PLAYER, aero_effect_slot(i)), 0, 0, 0);
    }
    wait_for_effects(rdram, ctx);
    for (uint32_t i = 0; i < EFFECT_SLOT_COUNT; ++i) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_delete_sound_player),
                        MEM_W(EFFECT_PLAYER, aero_effect_slot(i)), 0, 0, 0);
    }
}

void aero_run_audio_thread(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x78, CLIENT = 0x60, MESSAGE = 0x6C };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr message = ADD32(ctx->r29, MESSAGE);
    const gpr client = ADD32(ctx->r29, CLIENT);
    int running = 1;
    int resetting = 0;
    gpr previous = 0;
    POINTEE_W(message) = 0;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_add_scheduler_client), SCHEDULER, client, AUDIO_QUEUE, 0);
    while (running) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(osRecvMesg), AUDIO_QUEUE, message, OS_MESG_BLOCK, 0);
        switch (MEM_H(MESSAGE_TYPE, POINTEE_W(message))) {
            case MESSAGE_RETRACE:
                if (!resetting) {
                    const uint32_t index = (uint32_t)GLOBAL_W(AUDIO_FRAME_COUNT) % AUDIO_FRAME_RECORD_COUNT;
                    build_audio_frame(rdram, ctx, ELEMENT_W(AUDIO_FRAMES, index), previous);
                }
                GLOBAL_W(AUDIO_RETRACE_COUNT) = (int32_t)((uint32_t)GLOBAL_W(AUDIO_RETRACE_COUNT) + 1);
                break;
            case MESSAGE_TASK_DONE:
                finish_audio_frame(rdram, ctx);
                previous = MEM_W(MESSAGE_FRAME, POINTEE_W(message));
                break;
            case MESSAGE_RESET:
                resetting = 1;
                delete_players(rdram, ctx);
                break;
            case MESSAGE_QUIT:
                running = 0;
                break;
            default:
                break;
        }
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_stop_synthesizer), AUDIO_GLOBALS, 0, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_remove_scheduler_client), SCHEDULER, client, 0, 0);
    ctx->r29 = caller_stack;
}

typedef struct { gpr hit, previous; } BufferSearch;

static BufferSearch find_dma_buffer(uint8_t* rdram, uint32_t address, int32_t length) {
    BufferSearch search = {0, 0};
    const int32_t end = (int32_t)(address + (uint32_t)length);
    for (gpr buffer = MEM_W(CACHE_USED, SAMPLE_CACHE); buffer != 0; buffer = MEM_W(BUFFER_NEXT, buffer)) {
        const uint32_t start = (uint32_t)MEM_W(BUFFER_ROM_ADDRESS, buffer);
        if (address < start) break;
        if ((int32_t)(start + BUFFER_SIZE) >= end) {
            search.hit = buffer;
            break;
        }
        search.previous = buffer;
    }
    return search;
}

static void insert_used_buffer(uint8_t* rdram, recomp_context* ctx, gpr buffer, gpr previous) {
    if (previous != 0) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_insert_audio_node), buffer, previous, 0, 0);
        return;
    }
    const gpr first = MEM_W(CACHE_USED, SAMPLE_CACHE);
    MEM_W(CACHE_USED, SAMPLE_CACHE) = (int32_t)buffer;
    MEM_W(BUFFER_NEXT, buffer) = (int32_t)first;
    MEM_W(BUFFER_PREVIOUS, buffer) = 0;
    if (first != 0) MEM_W(BUFFER_PREVIOUS, first) = (int32_t)buffer;
}

static void request_samples(uint8_t* rdram, recomp_context* ctx, gpr address, gpr data) {
    const uint32_t request = (uint32_t)GLOBAL_W(PENDING_DMA_COUNT);
    GLOBAL_W(PENDING_DMA_COUNT) = (int32_t)(request + 1);
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = (int32_t)data;
    MEM_W(STACK_ARGUMENT(5), ctx->r29) = BUFFER_SIZE;
    MEM_W(STACK_ARGUMENT(6), ctx->r29) = (int32_t)AUDIO_MANAGER_DMA_QUEUE;
    aero_guest_call(rdram, ctx, AERO_ENTRY(osPiStartDma), ADD32(DMA_REQUESTS, request * DMA_REQUEST_SIZE),
                    DMA_HIGH_PRIORITY, DMA_READ, address);
}

void aero_read_samples(uint8_t* rdram, recomp_context* ctx) {
    const gpr address = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x48);
    const BufferSearch search = find_dma_buffer(rdram, (uint32_t)address, (int32_t)ctx->r5);
    gpr buffer = search.hit;
    if (buffer == 0) buffer = MEM_W(CACHE_FREE, SAMPLE_CACHE);
    if (search.hit != 0) {
        MEM_W(BUFFER_LAST_FRAME, buffer) = GLOBAL_W(AUDIO_FRAME_COUNT);
        const gpr offset = SUB32(address, MEM_W(BUFFER_ROM_ADDRESS, buffer));
        ctx->r2 = physical_address(rdram, ctx, ADD32(MEM_W(BUFFER_DATA, buffer), offset));
    } else if (buffer == 0) {
        ctx->r2 = physical_address(rdram, ctx, MEM_W(CACHE_USED, SAMPLE_CACHE));
    } else {
        MEM_W(CACHE_FREE, SAMPLE_CACHE) = MEM_W(BUFFER_NEXT, buffer);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_unlink_audio_node), buffer, 0, 0, 0);
        insert_used_buffer(rdram, ctx, buffer, search.previous);
        const int32_t odd = (int32_t)address & 1;
        const gpr even_address = ADD32(address, -odd);
        MEM_W(BUFFER_ROM_ADDRESS, buffer) = (int32_t)even_address;
        MEM_W(BUFFER_LAST_FRAME, buffer) = GLOBAL_W(AUDIO_FRAME_COUNT);
        const gpr data = MEM_W(BUFFER_DATA, buffer);
        request_samples(rdram, ctx, even_address, data);
        ctx->r2 = ADD32(physical_address(rdram, ctx, data), odd);
    }
    ctx->r29 = caller_stack;
}

void aero_open_sample_cache(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_BU(CACHE_OPEN, SAMPLE_CACHE) == 0) {
        MEM_W(CACHE_USED, SAMPLE_CACHE) = 0;
        MEM_W(CACHE_FREE, SAMPLE_CACHE) = (int32_t)DMA_BUFFERS;
        MEM_B(CACHE_OPEN, SAMPLE_CACHE) = 1;
    }
    POINTEE_W(ctx->r4) = (int32_t)SAMPLE_CACHE;
    ctx->r2 = (gpr)(int32_t)AERO_ENTRY(aero_read_samples);
}

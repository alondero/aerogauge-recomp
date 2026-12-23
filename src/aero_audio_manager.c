#include "aero_audio_library.h"

#define RETRACE_COUNT          AERO_GUEST(0x8007F550u, 0x8007F2E0u)
#define AUDIO_FRAME_COUNT      AERO_GUEST(0x8007F554u, 0x8007F2E4u)
#define PENDING_DMA_COUNT      AERO_GUEST(0x8007F558u, 0x8007F2E8u)
#define COMMAND_LIST_INDEX     AERO_GUEST(0x8007F55Cu, 0x8007F2ECu)
#define COMMAND_LISTS          AERO_GUEST(0x8010A190u, 0x80107280u)
#define AUDIO_FRAMES           AERO_GUEST(0x8010A198u, 0x80107288u)
#define AUDIO_THREAD           AERO_GUEST(0x8010A1A8u, 0x80107298u)
#define AUDIO_QUEUE            AERO_GUEST(0x8010A358u, 0x80107448u)
#define AUDIO_MESSAGES         AERO_GUEST(0x8010A370u, 0x80107460u)
#define REPLY_QUEUE            AERO_GUEST(0x8010A398u, 0x80107488u)
#define REPLY_MESSAGES         AERO_GUEST(0x8010A3B0u, 0x801074A0u)
#define AUDIO_GLOBALS          AERO_GUEST(0x8010A3D8u, 0x801074C8u)
#define AUDIO_THREAD_STACK_TOP AERO_GUEST(0x8010C428u, 0x80109518u)
#define DMA_CACHE              AERO_GUEST(0x8010C428u, 0x80109518u)
#define DMA_BUFFERS            AERO_GUEST(0x8010C438u, 0x80109528u)
#define SAMPLES_MINIMUM        AERO_GUEST(0x8010C758u, 0x80109848u)
#define SAMPLES_PER_FRAME      AERO_GUEST(0x8010C75Cu, 0x8010984Cu)
#define SAMPLES_MAXIMUM        AERO_GUEST(0x8010C760u, 0x80109850u)
#define COMMAND_LIST_CAPACITY  AERO_GUEST(0x8010C764u, 0x80109854u)
#define DMA_REQUESTS           AERO_GUEST(0x8010C768u, 0x80109858u)
#define DMA_QUEUE              AERO_GUEST(0x8010C948u, 0x80109A38u)
#define DMA_MESSAGES           AERO_GUEST(0x8010C960u, 0x80109A50u)
#define SCHEDULER              AERO_GUEST(0x801A8868u, 0x801A5888u)
#define SCHEDULER_QUEUE        AERO_GUEST(0x801AAAF0u, 0x801A7B10u)

#define RSP_BOOT_CODE          AERO_GUEST(0x8007BE00u, 0x8007BB90u)
#define RSP_BOOT_CODE_END      AERO_GUEST(0x8007BED0u, 0x8007BC60u)
#define RSP_AUDIO_CODE         AERO_GUEST(0x8007E730u, 0x8007E4C0u)
#define RSP_AUDIO_DATA         AERO_GUEST(0x800C7A10u, 0x800C4B00u)

#define SCHEDULER_ADD_CLIENT    AERO_ADDR(0x80064B3Cu, 0x8006549Cu)
#define SCHEDULER_REMOVE_CLIENT AERO_ADDR(0x80064B8Cu, 0x800654F0u)
#define RUN_AUDIO_THREAD        AERO_ADDR(0x80001A54u, 0x80001B5Cu)
#define OPEN_DMA_CACHE          AERO_ADDR(0x80002028u, 0x80002164u)
#define READ_SAMPLES            AERO_ADDR(0x80001E90u, 0x80001FB8u)

enum {
    SYNTHESIZER_DMA_CALLBACK = 0x10,
    SYNTHESIZER_HEAP = 0x14,
    SYNTHESIZER_OUTPUT_RATE = 0x18,
    SETTINGS_OUTPUT_RATE = 0,
    SETTINGS_FRAMES_PER_FIELD = 4,
    SETTINGS_COMMAND_CAPACITY = 8,

    COMMAND_LIST_COUNT = 2,
    COMMAND_SIZE = 8,
    AUDIO_FRAME_COUNT_IN_FLIGHT = 3,
    SAMPLE_BATCH = 16,
    SAMPLES_EXTRA = 0x60,
    STEREO_SAMPLE_SIZE = 4,
    AUDIO_THREAD_ID = 3,
    QUEUE_LENGTH = 10,
    DMA_QUEUE_LENGTH = 20,

    FRAME_SAMPLES = 0x00,
    FRAME_SAMPLE_COUNT = 0x04,
    FRAME_TASK = 0x08,
    FRAME_DONE_MESSAGE = 0x60,
    FRAME_DONE_FRAME = 0x64,
    FRAME_RECORD_SIZE = 0x80,

    TASK_NEXT = 0x00,
    TASK_FLAGS = 0x08,
    TASK_TYPE = 0x10,
    TASK_RSP_FLAGS = 0x14,
    TASK_BOOT = 0x18,
    TASK_BOOT_SIZE = 0x1C,
    TASK_CODE = 0x20,
    TASK_DATA = 0x28,
    TASK_DATA_SIZE = 0x2C,
    TASK_COMMANDS = 0x40,
    TASK_COMMANDS_SIZE = 0x44,
    TASK_YIELD = 0x48,
    TASK_YIELD_SIZE = 0x4C,
    TASK_QUEUE = 0x50,
    TASK_MESSAGE = 0x54,
    TASK_NEEDS_RSP = 2,
    TASK_AUDIO = 2,
    TASK_RSP_DEFAULT = 2,
    RSP_DATA_SIZE = 0x800,

    MESSAGE_RETRACE = 1,
    MESSAGE_TASK_DONE = 2,
    MESSAGE_RESET = 4,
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
    return aero_guest_result(rdram, ctx, SDK_OS_VIRTUAL_TO_PHYSICAL, address, 0, 0, 0);
}

static uint32_t samples_queued(uint8_t* rdram, recomp_context* ctx) {
    return (uint32_t)aero_guest_result(rdram, ctx, SDK_OS_AI_GET_LENGTH, 0, 0, 0, 0) / STEREO_SAMPLE_SIZE;
}

static void set_frame_sizes(uint8_t* rdram, uint32_t frames_per_field, int32_t output_rate) {
    const float exact = aero_unsigned_to_float(frames_per_field) * (float)output_rate / 60.0f;
    uint32_t samples = (uint32_t)aero_float_to_integer(exact);
    if (aero_unsigned_to_float(samples) < exact) ++samples;
    if (samples % SAMPLE_BATCH != 0) samples = samples / SAMPLE_BATCH * SAMPLE_BATCH + SAMPLE_BATCH;
    MEM_W(0, SAMPLES_PER_FRAME) = (int32_t)samples;
    MEM_W(0, SAMPLES_MINIMUM) = (int32_t)(samples - SAMPLE_BATCH);
    MEM_W(0, SAMPLES_MAXIMUM) = (int32_t)(samples + SAMPLES_EXTRA);
}

static void create_dma_buffers(uint8_t* rdram, recomp_context* ctx, gpr synthesizer) {
    MEM_W(BUFFER_PREVIOUS, DMA_BUFFERS) = 0;
    MEM_W(BUFFER_NEXT, DMA_BUFFERS) = 0;
    for (int32_t i = 0; i < BUFFER_COUNT; ++i) {
        const gpr buffer = ADD32(DMA_BUFFERS, i * BUFFER_RECORD_SIZE);
        if (i + 1 < BUFFER_COUNT) {
            aero_guest_call(rdram, ctx, AL_LINK, ADD32(buffer, BUFFER_RECORD_SIZE), buffer, 0, 0);
        }
        MEM_W(BUFFER_DATA, buffer) = (int32_t)aero_audio_allocate(rdram, ctx, MEM_W(SYNTHESIZER_HEAP, synthesizer),
                                                                  1, BUFFER_SIZE);
    }
}

static void create_command_lists(uint8_t* rdram, recomp_context* ctx, gpr synthesizer, gpr settings) {
    for (int32_t i = 0; i < COMMAND_LIST_COUNT; ++i) {
        const int32_t size = (int32_t)((uint32_t)MEM_W(SETTINGS_COMMAND_CAPACITY, settings) * COMMAND_SIZE);
        MEM_W(i * 4, COMMAND_LISTS) = (int32_t)aero_audio_allocate(rdram, ctx, MEM_W(SYNTHESIZER_HEAP, synthesizer),
                                                                   1, size);
    }
    MEM_W(0, COMMAND_LIST_CAPACITY) = MEM_W(SETTINGS_COMMAND_CAPACITY, settings);
}

static void create_audio_frames(uint8_t* rdram, recomp_context* ctx, gpr synthesizer) {
    for (int32_t i = 0; i < AUDIO_FRAME_COUNT_IN_FLIGHT; ++i) {
        const gpr frame = aero_audio_allocate(rdram, ctx, MEM_W(SYNTHESIZER_HEAP, synthesizer), 1, FRAME_RECORD_SIZE);
        MEM_W(i * 4, AUDIO_FRAMES) = (int32_t)frame;
        MEM_H(FRAME_DONE_MESSAGE, frame) = MESSAGE_TASK_DONE;
        MEM_W(FRAME_DONE_FRAME, frame) = (int32_t)frame;
        const int32_t size = (int32_t)((uint32_t)MEM_W(0, SAMPLES_MAXIMUM) * STEREO_SAMPLE_SIZE);
        const gpr samples = aero_audio_allocate(rdram, ctx, MEM_W(SYNTHESIZER_HEAP, synthesizer), 1, size);
        MEM_W(FRAME_SAMPLES, MEM_W(i * 4, AUDIO_FRAMES)) = (int32_t)samples;
    }
}

void aero_start_audio_manager(uint8_t* rdram, recomp_context* ctx, gpr synthesizer, gpr priority, gpr settings) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x38);
    MEM_W(SYNTHESIZER_DMA_CALLBACK, synthesizer) = (int32_t)OPEN_DMA_CACHE;
    const int32_t output_rate = (int32_t)aero_guest_result(rdram, ctx, SDK_OS_AI_SET_FREQUENCY,
                                                           MEM_W(SETTINGS_OUTPUT_RATE, settings), 0, 0, ctx->r7);
    MEM_W(SYNTHESIZER_OUTPUT_RATE, synthesizer) = output_rate;
    set_frame_sizes(rdram, (uint32_t)MEM_W(SETTINGS_FRAMES_PER_FIELD, settings), output_rate);
    aero_guest_call(rdram, ctx, AL_INIT, AUDIO_GLOBALS, synthesizer, 0, 0);
    create_dma_buffers(rdram, ctx, synthesizer);
    create_command_lists(rdram, ctx, synthesizer, settings);
    create_audio_frames(rdram, ctx, synthesizer);
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, REPLY_QUEUE, REPLY_MESSAGES, QUEUE_LENGTH, 0);
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, AUDIO_QUEUE, AUDIO_MESSAGES, QUEUE_LENGTH, 0);
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, DMA_QUEUE, DMA_MESSAGES, DMA_QUEUE_LENGTH, 0);
    MEM_W(0x10, ctx->r29) = (int32_t)AUDIO_THREAD_STACK_TOP;
    MEM_W(0x14, ctx->r29) = (int32_t)priority;
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_THREAD, AUDIO_THREAD, AUDIO_THREAD_ID, (gpr)(int32_t)RUN_AUDIO_THREAD, 0);
    aero_guest_call(rdram, ctx, SDK_OS_START_THREAD, AUDIO_THREAD, 0, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_create_audio_manager(uint8_t* rdram, recomp_context* ctx) {
    aero_start_audio_manager(rdram, ctx, ctx->r4, ctx->r5, ctx->r6);
}

static void drain_dma_messages(uint8_t* rdram, recomp_context* ctx, gpr message) {
    for (uint32_t i = 0; i < (uint32_t)MEM_W(0, PENDING_DMA_COUNT); ++i) {
        aero_guest_call(rdram, ctx, SDK_OS_RECV_MESG, DMA_QUEUE, message, OS_MESG_NOBLOCK, 0);
    }
}

static void free_dma_buffer(uint8_t* rdram, recomp_context* ctx, gpr buffer, gpr next) {
    if (MEM_W(CACHE_USED, DMA_CACHE) == (int32_t)buffer) MEM_W(CACHE_USED, DMA_CACHE) = (int32_t)next;
    aero_guest_call(rdram, ctx, AL_UNLINK, buffer, 0, 0, 0);
    const gpr first_free = MEM_W(CACHE_FREE, DMA_CACHE);
    if (first_free != 0) {
        aero_guest_call(rdram, ctx, AL_LINK, buffer, first_free, 0, 0);
        return;
    }
    MEM_W(CACHE_FREE, DMA_CACHE) = (int32_t)buffer;
    MEM_W(BUFFER_NEXT, buffer) = 0;
    MEM_W(BUFFER_PREVIOUS, buffer) = 0;
}

static void release_old_buffers(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x48, MESSAGE = 0x40 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr message = ADD32(ctx->r29, MESSAGE);
    MEM_W(0, message) = 0;
    drain_dma_messages(rdram, ctx, message);
    gpr next;
    for (gpr buffer = MEM_W(CACHE_USED, DMA_CACHE); buffer != 0; buffer = next) {
        next = MEM_W(BUFFER_NEXT, buffer);
        const uint32_t expiry = (uint32_t)MEM_W(BUFFER_LAST_FRAME, buffer) + BUFFER_FRAMES_KEPT;
        if (expiry < (uint32_t)MEM_W(0, AUDIO_FRAME_COUNT)) free_dma_buffer(rdram, ctx, buffer, next);
    }
    MEM_W(0, PENDING_DMA_COUNT) = 0;
    MEM_W(0, AUDIO_FRAME_COUNT) = (int32_t)((uint32_t)MEM_W(0, AUDIO_FRAME_COUNT) + 1);
    ctx->r29 = caller_stack;
}

void aero_release_sample_buffers(uint8_t* rdram, recomp_context* ctx) {
    release_old_buffers(rdram, ctx);
}

static void write_audio_task(uint8_t* rdram, gpr frame, gpr commands_end) {
    const gpr task = ADD32(frame, FRAME_TASK);
    const gpr commands = MEM_W(MEM_W(0, COMMAND_LIST_INDEX) * 4, COMMAND_LISTS);
    MEM_W(TASK_NEXT, task) = 0;
    MEM_W(TASK_QUEUE, task) = (int32_t)AUDIO_QUEUE;
    MEM_W(TASK_MESSAGE, task) = (int32_t)ADD32(frame, FRAME_DONE_MESSAGE);
    MEM_W(TASK_FLAGS, task) = TASK_NEEDS_RSP;
    MEM_W(TASK_COMMANDS, task) = (int32_t)commands;
    MEM_W(TASK_COMMANDS_SIZE, task) = (int32_t)SUB32(commands_end, commands) & -COMMAND_SIZE;
    MEM_W(TASK_TYPE, task) = TASK_AUDIO;
    MEM_W(TASK_BOOT, task) = (int32_t)RSP_BOOT_CODE;
    MEM_W(TASK_BOOT_SIZE, task) = (int32_t)(RSP_BOOT_CODE_END - RSP_BOOT_CODE);
    MEM_W(TASK_RSP_FLAGS, task) = TASK_RSP_DEFAULT;
    MEM_W(TASK_CODE, task) = (int32_t)RSP_AUDIO_CODE;
    MEM_W(TASK_DATA, task) = (int32_t)RSP_AUDIO_DATA;
    MEM_W(TASK_DATA_SIZE, task) = RSP_DATA_SIZE;
    MEM_W(TASK_YIELD, task) = 0;
    MEM_W(TASK_YIELD_SIZE, task) = 0;
}

static int32_t next_frame_samples(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t queued = samples_queued(rdram, ctx);
    const uint32_t wanted = (uint32_t)MEM_W(0, SAMPLES_PER_FRAME) - queued + SAMPLES_EXTRA;
    const int16_t samples = (int16_t)(wanted & 0xFFF0);
    const uint32_t minimum = (uint32_t)MEM_W(0, SAMPLES_MINIMUM);
    return (uint32_t)(int32_t)samples < minimum ? (int16_t)minimum : samples;
}

static int32_t build_audio_frame(uint8_t* rdram, recomp_context* ctx, gpr frame, gpr previous) {
    enum { FRAME = 0x40, COMMANDS_USED = 0x34 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    release_old_buffers(rdram, ctx);
    const gpr samples = physical_address(rdram, ctx, MEM_W(FRAME_SAMPLES, frame));
    if (previous != 0) {
        aero_guest_call(rdram, ctx, SDK_OS_AI_SET_NEXT_BUFFER, MEM_W(FRAME_SAMPLES, previous),
                        MEM_H(FRAME_SAMPLE_COUNT, previous) * STEREO_SAMPLE_SIZE, 0, 0);
    }
    const int32_t count = next_frame_samples(rdram, ctx);
    MEM_H(FRAME_SAMPLE_COUNT, frame) = (int16_t)count;
    const gpr commands = MEM_W(MEM_W(0, COMMAND_LIST_INDEX) * 4, COMMAND_LISTS);
    const gpr commands_used = ADD32(ctx->r29, COMMANDS_USED);
    const gpr commands_end = aero_guest_result(rdram, ctx, AL_AUDIO_FRAME, commands, commands_used, samples, count);
    const int32_t submitted = MEM_W(0, commands_used) != 0;
    if (submitted) {
        write_audio_task(rdram, frame, commands_end);
        aero_guest_call(rdram, ctx, SDK_OS_SEND_MESG, MEM_W(0, SCHEDULER_QUEUE), ADD32(frame, FRAME_TASK),
                        OS_MESG_BLOCK, 0);
        MEM_W(0, COMMAND_LIST_INDEX) = MEM_W(0, COMMAND_LIST_INDEX) ^ 1;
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
    return (int32_t)aero_guest_result(rdram, ctx, AL_SOUNDS_GET_STATE, MEM_W(EFFECT_PLAYER, aero_effect_slot(slot)),
                                      0, 0, 0);
}

static void wait_for_effects(uint8_t* rdram, recomp_context* ctx) {
    enum { SOUND_STOPPED = 0, ALL_STOPPED = (1 << EFFECT_SLOT_COUNT) - 1 };
    int32_t stopped = 0;
    while (stopped != ALL_STOPPED) {
        for (uint32_t i = 0; i < EFFECT_SLOT_COUNT; ++i) {
            if (stopped >> i != 0) continue;
            if (effect_player_state(rdram, ctx, i) == SOUND_STOPPED) stopped |= 1 << i;
        }
    }
}

static void delete_players(uint8_t* rdram, recomp_context* ctx) {
    for (uint32_t i = 0; i < SEQUENCE_SLOT_COUNT; ++i) {
        const gpr player = MEM_W(SEQUENCE_PLAYER, aero_sequence_slot(i));
        aero_guest_call(rdram, ctx, AL_PLAYER_STOP, player, 0, 0, 0);
        aero_guest_call(rdram, ctx, AL_PLAYER_DELETE, player, 0, 0, 0);
    }
    for (uint32_t i = 0; i < EFFECT_SLOT_COUNT; ++i) {
        aero_guest_call(rdram, ctx, AL_SOUNDS_STOP, MEM_W(EFFECT_PLAYER, aero_effect_slot(i)), 0, 0, 0);
    }
    wait_for_effects(rdram, ctx);
    for (uint32_t i = 0; i < EFFECT_SLOT_COUNT; ++i) {
        aero_guest_call(rdram, ctx, AL_SOUNDS_DELETE, MEM_W(EFFECT_PLAYER, aero_effect_slot(i)), 0, 0, 0);
    }
}

void aero_run_audio_thread(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x78, CLIENT = 0x60, MESSAGE = 0x6C, MESSAGE_FRAME = 0x04 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr message = ADD32(ctx->r29, MESSAGE);
    const gpr client = ADD32(ctx->r29, CLIENT);
    int running = 1;
    int resetting = 0;
    gpr previous = 0;
    MEM_W(0, message) = 0;
    aero_guest_call(rdram, ctx, SCHEDULER_ADD_CLIENT, SCHEDULER, client, AUDIO_QUEUE, 0);
    while (running) {
        aero_guest_call(rdram, ctx, SDK_OS_RECV_MESG, AUDIO_QUEUE, message, OS_MESG_BLOCK, 0);
        switch (MEM_H(0, MEM_W(0, message))) {
            case MESSAGE_RETRACE:
                if (!resetting) {
                    const uint32_t index = (uint32_t)MEM_W(0, AUDIO_FRAME_COUNT) % AUDIO_FRAME_COUNT_IN_FLIGHT;
                    build_audio_frame(rdram, ctx, MEM_W(index * 4, AUDIO_FRAMES), previous);
                }
                MEM_W(0, RETRACE_COUNT) = (int32_t)((uint32_t)MEM_W(0, RETRACE_COUNT) + 1);
                break;
            case MESSAGE_TASK_DONE:
                finish_audio_frame(rdram, ctx);
                previous = MEM_W(MESSAGE_FRAME, MEM_W(0, message));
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
    aero_guest_call(rdram, ctx, AL_CLOSE, AUDIO_GLOBALS, 0, 0, 0);
    aero_guest_call(rdram, ctx, SCHEDULER_REMOVE_CLIENT, SCHEDULER, client, 0, 0);
    ctx->r29 = caller_stack;
}

typedef struct { gpr hit, previous; } BufferSearch;

static BufferSearch find_dma_buffer(uint8_t* rdram, uint32_t address, int32_t length) {
    BufferSearch search = {0, 0};
    const int32_t end = (int32_t)(address + (uint32_t)length);
    for (gpr buffer = MEM_W(CACHE_USED, DMA_CACHE); buffer != 0; buffer = MEM_W(BUFFER_NEXT, buffer)) {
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
        aero_guest_call(rdram, ctx, AL_LINK, buffer, previous, 0, 0);
        return;
    }
    const gpr first = MEM_W(CACHE_USED, DMA_CACHE);
    MEM_W(CACHE_USED, DMA_CACHE) = (int32_t)buffer;
    MEM_W(BUFFER_NEXT, buffer) = (int32_t)first;
    MEM_W(BUFFER_PREVIOUS, buffer) = 0;
    if (first != 0) MEM_W(BUFFER_PREVIOUS, first) = (int32_t)buffer;
}

static void request_samples(uint8_t* rdram, recomp_context* ctx, gpr address, gpr data) {
    const uint32_t request = (uint32_t)MEM_W(0, PENDING_DMA_COUNT);
    MEM_W(0, PENDING_DMA_COUNT) = (int32_t)(request + 1);
    MEM_W(0x10, ctx->r29) = (int32_t)data;
    MEM_W(0x14, ctx->r29) = BUFFER_SIZE;
    MEM_W(0x18, ctx->r29) = (int32_t)DMA_QUEUE;
    aero_guest_call(rdram, ctx, SDK_OS_PI_START_DMA, ADD32(DMA_REQUESTS, request * DMA_REQUEST_SIZE),
                    DMA_HIGH_PRIORITY, DMA_READ, address);
}

void aero_read_samples(uint8_t* rdram, recomp_context* ctx) {
    const gpr address = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x48);
    const BufferSearch search = find_dma_buffer(rdram, (uint32_t)address, (int32_t)ctx->r5);
    gpr buffer = search.hit;
    if (buffer == 0) buffer = MEM_W(CACHE_FREE, DMA_CACHE);
    if (search.hit != 0) {
        MEM_W(BUFFER_LAST_FRAME, buffer) = MEM_W(0, AUDIO_FRAME_COUNT);
        const gpr offset = SUB32(address, MEM_W(BUFFER_ROM_ADDRESS, buffer));
        ctx->r2 = physical_address(rdram, ctx, ADD32(MEM_W(BUFFER_DATA, buffer), offset));
    } else if (buffer == 0) {
        ctx->r2 = physical_address(rdram, ctx, MEM_W(CACHE_USED, DMA_CACHE));
    } else {
        MEM_W(CACHE_FREE, DMA_CACHE) = MEM_W(BUFFER_NEXT, buffer);
        aero_guest_call(rdram, ctx, AL_UNLINK, buffer, 0, 0, 0);
        insert_used_buffer(rdram, ctx, buffer, search.previous);
        const int32_t odd = (int32_t)address & 1;
        const gpr even_address = ADD32(address, -odd);
        MEM_W(BUFFER_ROM_ADDRESS, buffer) = (int32_t)even_address;
        MEM_W(BUFFER_LAST_FRAME, buffer) = MEM_W(0, AUDIO_FRAME_COUNT);
        const gpr data = MEM_W(BUFFER_DATA, buffer);
        request_samples(rdram, ctx, even_address, data);
        ctx->r2 = ADD32(physical_address(rdram, ctx, data), odd);
    }
    ctx->r29 = caller_stack;
}

void aero_open_sample_cache(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_BU(CACHE_OPEN, DMA_CACHE) == 0) {
        MEM_W(CACHE_USED, DMA_CACHE) = 0;
        MEM_W(CACHE_FREE, DMA_CACHE) = (int32_t)DMA_BUFFERS;
        MEM_B(CACHE_OPEN, DMA_CACHE) = 1;
    }
    MEM_W(0, ctx->r4) = (int32_t)DMA_CACHE;
    ctx->r2 = (gpr)(int32_t)READ_SAMPLES;
}

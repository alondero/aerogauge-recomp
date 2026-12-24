#include "aero_audio_commands.h"

#define RENDER_MAIN_BUS       AERO_ADDR(0x80071C50u, 0x80071F70u)
#define SET_MAIN_BUS          AERO_ADDR(0x80071C20u, 0x80071F40u)
#define RENDER_AUXILIARY_BUS  AERO_ADDR(0x80073850u, 0x80073B70u)
#define SET_AUXILIARY_BUS     AERO_ADDR(0x80073820u, 0x80073B40u)
#define RENDER_SAVE           AERO_ADDR(0x80073964u, 0x80073C84u)
#define SET_SAVE              AERO_ADDR(0x80073930u, 0x80073C50u)
#define RENDER_RESAMPLER      AERO_ADDR(0x800729ACu, 0x80072CCCu)
#define SET_RESAMPLER         AERO_ADDR(0x800728C0u, 0x80072BE0u)
#define RENDER_DECODER        AERO_ADDR(0x8007241Cu, 0x8007273Cu)
#define RENDER_RAW            AERO_ADDR(0x80071F44u, 0x80072264u)
#define SET_DECODER           AERO_ADDR(0x80071D70u, 0x80072090u)
#define RENDER_ENVELOPE       AERO_ADDR(0x800732CCu, 0x800735ECu)
#define SET_ENVELOPE          AERO_ADDR(0x80072CD4u, 0x80072FF4u)

enum {
    TYPE_DECODER = 0,
    TYPE_RESAMPLER = 1,
    TYPE_SAVE = 3,
    TYPE_ENVELOPE = 4,
    TYPE_AUXILIARY_BUS = 6,
    TYPE_MAIN_BUS = 7,

    BUS_SOURCE_COUNT = 0x14,
    BUS_SOURCE_LIMIT = 0x18,
    BUS_SOURCES = 0x1C,

    SAVE_OUTPUT = 0x14,
    SAVE_FIRST = 0x18,

    RESAMPLER_STATE = 0x14,
    RESAMPLER_RATIO = 0x18,
    RESAMPLER_FIXED_PITCH = 0x1C,
    RESAMPLER_FRACTION = 0x20,
    RESAMPLER_FIRST = 0x24,
    RESAMPLER_UPDATES = 0x28,
    RESAMPLER_LAST_UPDATE = 0x2C,
    RESAMPLER_MOTION = 0x30,

    DECODER_STATE = 0x14,
    DECODER_LOOP_STATE = 0x18,
    DECODER_LOOP_START = 0x1C,
    DECODER_LOOP_END = 0x20,
    DECODER_LOOP_COUNT = 0x24,
    DECODER_WAVE = 0x28,
    DECODER_BOOK_BYTES = 0x2C,
    DECODER_DMA = 0x30,
    DECODER_DMA_STATE = 0x34,
    DECODER_SAMPLE = 0x38,
    DECODER_LAST_SAMPLE = 0x3C,
    DECODER_FIRST = 0x40,
    DECODER_INPUT = 0x44,

    ENVELOPE_STATE = 0x14,
    ENVELOPE_PAN = 0x18,
    ENVELOPE_VOLUME = 0x1A,
    ENVELOPE_LEFT = 0x1C,
    ENVELOPE_RIGHT = 0x1E,
    ENVELOPE_DRY = 0x20,
    ENVELOPE_WET = 0x22,
    ENVELOPE_LEFT_FRACTION = 0x24,
    ENVELOPE_LEFT_RATE = 0x26,
    ENVELOPE_LEFT_TARGET = 0x28,
    ENVELOPE_RIGHT_FRACTION = 0x2A,
    ENVELOPE_RIGHT_RATE = 0x2C,
    ENVELOPE_RIGHT_TARGET = 0x2E,
    ENVELOPE_ELAPSED = 0x30,
    ENVELOPE_DURATION = 0x34,
    ENVELOPE_FIRST = 0x38,
    ENVELOPE_UPDATES = 0x3C,
    ENVELOPE_LAST_UPDATE = 0x40,
    ENVELOPE_OFFSET = 0x44,
    ENVELOPE_MOTION = 0x48,

    WAVE_BASE = 0x00,
    WAVE_LENGTH = 0x04,
    WAVE_TYPE = 0x08,
    WAVE_LOOP = 0x0C,
    WAVE_BOOK = 0x10,
    WAVE_COMPRESSED = 0,
    WAVE_RAW = 1,
    BOOK_ENTRIES = 0x08,
    LOOP_START = 0x00,
    LOOP_END = 0x04,
    LOOP_COUNT = 0x08,
    LOOP_STATE = 0x0C,
    LOOP_FOREVER = -1,

    STATE_BYTES = 0x20,
    ENVELOPE_STATE_BYTES = 0x50,
    FRAME_SAMPLES = 16,
    FRAME_BYTES = 9,
    DECODE_LOOP = 2,
    SEGMENT_MASK = 0x1FFFFFFF,
};

static gpr append_source(uint8_t* rdram, gpr bus, int32_t type, int32_t source) {
    if (type == FILTER_ADD_SOURCE) {
        const int32_t count = MEM_W(BUS_SOURCE_COUNT, bus);
        MEM_W(count * 4, MEM_W(BUS_SOURCES, bus)) = source;
        MEM_W(BUS_SOURCE_COUNT, bus) = MEM_W(BUS_SOURCE_COUNT, bus) + 1;
    }
    return 0;
}

void aero_set_main_bus(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = append_source(rdram, ctx->r4, (int32_t)ctx->r5, (int32_t)ctx->r6);
}

void aero_set_auxiliary_bus(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = append_source(rdram, ctx->r4, (int32_t)ctx->r5, (int32_t)ctx->r6);
}

void aero_render_main_bus(uint8_t* rdram, recomp_context* ctx) {
    enum { UNITY = 0x7FFF };
    const gpr bus = ctx->r4;
    const gpr buffer = ctx->r5;
    const int32_t samples = (int32_t)ctx->r6;
    const gpr offset = ctx->r7;
    const uint32_t bytes = (uint32_t)samples * 2;
    const gpr sources = MEM_W(BUS_SOURCES, bus);
    gpr list = MEM_W(RENDER_COMMANDS, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0x48);
    list = aero_audio_command(rdram, list, AUDIO_CLEAR, BUFFER_LEFT, bytes);
    list = aero_audio_command(rdram, list, AUDIO_CLEAR, BUFFER_RIGHT, bytes);
    for (int32_t i = 0; i < MEM_W(BUS_SOURCE_COUNT, bus); ++i) {
        list = aero_filter_render(rdram, ctx, MEM_W(i * 4, sources), buffer, samples, offset, list);
        list = aero_audio_buffer(rdram, list, 0, 0, bytes);
        list = aero_audio_command(rdram, list, AUDIO_MIX, UNITY, aero_halves(BUFFER_AUXILIARY_LEFT, BUFFER_LEFT));
        list = aero_audio_command(rdram, list, AUDIO_MIX, UNITY, aero_halves(BUFFER_AUXILIARY_RIGHT, BUFFER_RIGHT));
    }
    ctx->r2 = list;
    ctx->r29 = caller_stack;
}

void aero_render_auxiliary_bus(uint8_t* rdram, recomp_context* ctx) {
    const gpr bus = ctx->r4;
    const gpr buffer = ctx->r5;
    const int32_t samples = (int32_t)ctx->r6;
    const gpr offset = ctx->r7;
    const uint32_t bytes = (uint32_t)samples * 2;
    const gpr sources = MEM_W(BUS_SOURCES, bus);
    gpr list = MEM_W(RENDER_COMMANDS, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    list = aero_audio_command(rdram, list, AUDIO_CLEAR, BUFFER_AUXILIARY_LEFT, bytes);
    list = aero_audio_command(rdram, list, AUDIO_CLEAR, BUFFER_AUXILIARY_RIGHT, bytes);
    for (int32_t i = 0; i < MEM_W(BUS_SOURCE_COUNT, bus); ++i) {
        list = aero_filter_render(rdram, ctx, MEM_W(i * 4, sources), buffer, samples, offset, list);
    }
    ctx->r2 = list;
    ctx->r29 = caller_stack;
}

void aero_set_save_filter(uint8_t* rdram, recomp_context* ctx) {
    const int32_t type = (int32_t)ctx->r5;
    if (type == FILTER_SET_SOURCE) MEM_W(FILTER_SOURCE, ctx->r4) = (int32_t)ctx->r6;
    else if (type == FILTER_SET_OUTPUT) MEM_W(SAVE_OUTPUT, ctx->r4) = (int32_t)ctx->r6;
    ctx->r2 = 0;
}

void aero_render_save_filter(uint8_t* rdram, recomp_context* ctx) {
    const gpr filter = ctx->r4;
    const uint32_t samples = (uint32_t)ctx->r6;
    const gpr commands = MEM_W(RENDER_COMMANDS, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    gpr list = aero_filter_render(rdram, ctx, MEM_W(FILTER_SOURCE, filter), ctx->r5, (int32_t)samples, ctx->r7, commands);
    list = aero_audio_buffer(rdram, list, 0, 0, samples * 2);
    list = aero_audio_command(rdram, list, AUDIO_INTERLEAVE, 0, aero_halves(BUFFER_LEFT, BUFFER_RIGHT));
    list = aero_audio_buffer(rdram, list, 0, 0, samples * 4);
    MEM_W(0, list) = AUDIO_SAVE << 24;
    MEM_W(4, list) = MEM_W(SAVE_OUTPUT, filter);
    ctx->r2 = ADD32(list, COMMAND_SIZE);
    ctx->r29 = caller_stack;
}

void aero_set_resampler(uint8_t* rdram, recomp_context* ctx) {
    const gpr filter = ctx->r4;
    const int32_t type = (int32_t)ctx->r5;
    const int32_t value = (int32_t)ctx->r6;
    const gpr source = MEM_W(FILTER_SOURCE, filter);
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    switch (type) {
        case FILTER_SET_SOURCE: MEM_W(FILTER_SOURCE, filter) = value; break;
        case FILTER_RESET:
            MEM_W(RESAMPLER_FIRST, filter) = 1;
            MEM_W(RESAMPLER_MOTION, filter) = 0;
            MEM_W(RESAMPLER_FIXED_PITCH, filter) = 0;
            aero_guest_store_f32(rdram, filter, RESAMPLER_FRACTION, 0.0f);
            if (source != 0) aero_filter_set(rdram, ctx, source, FILTER_RESET, 0);
            break;
        case FILTER_START:
            MEM_W(RESAMPLER_MOTION, filter) = 1;
            if (source != 0) aero_filter_set(rdram, ctx, source, FILTER_START, 0);
            break;
        case FILTER_SET_PITCH: MEM_W(RESAMPLER_RATIO, filter) = value; break;
        case FILTER_SET_FIXED_PITCH: MEM_W(RESAMPLER_FIXED_PITCH, filter) = 1; break;
        default:
            if (source != 0) aero_filter_set(rdram, ctx, source, type, value);
            break;
    }
    ctx->r2 = 0;
    ctx->r29 = caller_stack;
}

void aero_render_resampler(uint8_t* rdram, recomp_context* ctx) {
    enum { INPUT = 0x46, INPUT_BUFFER = 0x140 };
    const gpr filter = ctx->r4;
    const gpr output = ctx->r5;
    const int32_t samples = (int32_t)ctx->r6;
    const gpr offset = ctx->r7;
    const gpr source = MEM_W(FILTER_SOURCE, filter);
    gpr list = MEM_W(RENDER_COMMANDS, ctx->r29);
    if (samples == 0) {
        ctx->r2 = list;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, 0x50);
    const gpr input = ADD32(ctx->r29, INPUT);
    MEM_H(0, input) = INPUT_BUFFER;
    if (MEM_W(RESAMPLER_FIXED_PITCH, filter) != 0) {
        list = aero_filter_render(rdram, ctx, source, input, samples, offset, list);
        list = aero_audio_command(rdram, list, AUDIO_MOVE, (uint32_t)MEM_H(0, input),
                                  aero_halves((uint32_t)MEM_H(0, output), (uint32_t)samples * 2));
    } else {
        float ratio = aero_guest_load_f32(rdram, filter, RESAMPLER_RATIO);
        if ((double)ratio > 1.99996) ratio = 1.99996f;
        ratio = (float)TRUNC_W_S(ratio * 32768.0f) / 32768.0f;
        aero_guest_store_f32(rdram, filter, RESAMPLER_RATIO, ratio);
        const float wanted = aero_guest_load_f32(rdram, filter, RESAMPLER_FRACTION) + ratio * (float)samples;
        const int32_t input_samples = TRUNC_W_S(wanted);
        aero_guest_store_f32(rdram, filter, RESAMPLER_FRACTION, wanted - (float)input_samples);
        list = aero_filter_render(rdram, ctx, source, input, input_samples, offset, list);
        const uint32_t step = (uint32_t)TRUNC_W_S(aero_guest_load_f32(rdram, filter, RESAMPLER_RATIO) * 32768.0f);
        list = aero_audio_buffer(rdram, list, (uint32_t)MEM_H(0, input), (uint32_t)MEM_H(0, output), (uint32_t)samples * 2);
        const uint32_t flags = (uint32_t)MEM_W(RESAMPLER_FIRST, filter) & 0xFF;
        list = aero_audio_memory_command(rdram, ctx, list, AUDIO_RESAMPLE, aero_halves(flags, step), filter,
                                         RESAMPLER_STATE);
        MEM_W(RESAMPLER_FIRST, filter) = 0;
    }
    ctx->r2 = list;
    ctx->r29 = caller_stack;
}

void aero_scale_by_power_of_two(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    const uint32_t exponent = (uint32_t)ctx->r6;
    if (exponent != 0) ctx->f12.d *= (double)(int32_t)(1u << (exponent & 31));
    ctx->f0.d = ctx->f12.d;
}

void aero_set_decoder(uint8_t* rdram, recomp_context* ctx) {
    const gpr filter = ctx->r4;
    const int32_t type = (int32_t)ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    if (type == FILTER_RESET) {
        const gpr wave = MEM_W(DECODER_WAVE, filter);
        MEM_W(DECODER_LAST_SAMPLE, filter) = 0;
        MEM_W(DECODER_FIRST, filter) = 1;
        MEM_W(DECODER_SAMPLE, filter) = 0;
        if (wave != 0) {
            MEM_W(DECODER_INPUT, filter) = MEM_W(WAVE_BASE, wave);
            const uint32_t format = MEM_BU(WAVE_TYPE, wave);
            const gpr loop = MEM_W(WAVE_LOOP, wave);
            if ((format == WAVE_COMPRESSED || format == WAVE_RAW) && loop != 0) {
                MEM_W(DECODER_LOOP_COUNT, filter) = MEM_W(LOOP_COUNT, loop);
            }
        }
    } else if (type == FILTER_SET_WAVE) {
        const gpr wave = ctx->r6;
        MEM_W(DECODER_WAVE, filter) = (int32_t)wave;
        MEM_W(DECODER_SAMPLE, filter) = 0;
        MEM_W(DECODER_INPUT, filter) = MEM_W(WAVE_BASE, wave);
        const uint32_t format = MEM_BU(WAVE_TYPE, wave);
        if (format == WAVE_COMPRESSED) {
            MEM_W(FILTER_RENDER, filter) = (int32_t)RENDER_DECODER;
            MEM_W(WAVE_LENGTH, wave) = MEM_W(WAVE_LENGTH, wave) / FRAME_BYTES * FRAME_BYTES;
            const gpr book = MEM_W(WAVE_BOOK, wave);
            MEM_W(DECODER_BOOK_BYTES, filter) = (int32_t)(((uint32_t)MEM_W(0, book) << 4) * (uint32_t)MEM_W(4, book));
        } else if (format == WAVE_RAW) {
            MEM_W(FILTER_RENDER, filter) = (int32_t)RENDER_RAW;
        }
        if (format == WAVE_COMPRESSED || format == WAVE_RAW) {
            const gpr loop = MEM_W(WAVE_LOOP, wave);
            MEM_W(DECODER_LOOP_START, filter) = loop != 0 ? MEM_W(LOOP_START, loop) : 0;
            MEM_W(DECODER_LOOP_END, filter) = loop != 0 ? MEM_W(LOOP_END, loop) : 0;
            MEM_W(DECODER_LOOP_COUNT, filter) = loop != 0 ? MEM_W(LOOP_COUNT, loop) : 0;
            if (loop != 0 && format == WAVE_COMPRESSED) {
                aero_guest_call(rdram, ctx, AUDIO_COPY_BYTES, ADD32(loop, LOOP_STATE), MEM_W(DECODER_LOOP_STATE, filter),
                                STATE_BYTES, 0);
            }
        }
    }
    ctx->r29 = caller_stack;
}

static void advance_loop(uint8_t* rdram, gpr filter) {
    const int32_t loops = MEM_W(DECODER_LOOP_COUNT, filter);
    if (loops != LOOP_FOREVER && loops != 0) MEM_W(DECODER_LOOP_COUNT, filter) = loops - 1;
}

static int32_t samples_before_loop(uint8_t* rdram, gpr filter, int32_t samples) {
    const uint32_t loop = (uint32_t)MEM_W(DECODER_LOOP_END, filter) - (uint32_t)MEM_W(DECODER_LOOP_START, filter);
    return (uint32_t)samples < loop ? samples : (int32_t)loop;
}

static int crosses_loop(uint8_t* rdram, gpr filter, int32_t samples) {
    return (uint32_t)MEM_W(DECODER_LOOP_END, filter) < (uint32_t)MEM_W(DECODER_SAMPLE, filter) + (uint32_t)samples &&
           MEM_W(DECODER_LOOP_COUNT, filter) != 0;
}

static gpr load_input(uint8_t* rdram, recomp_context* ctx, gpr filter, int32_t bytes, gpr list, uint32_t* alignment,
                      uint32_t* output, uint32_t output_alignment) {
    const uint32_t loaded = (uint32_t)aero_guest_result(rdram, ctx, MEM_W(DECODER_DMA, filter),
                                                        MEM_W(DECODER_INPUT, filter), bytes,
                                                        MEM_W(DECODER_DMA_STATE, filter), 0);
    *alignment = loaded & 7;
    const uint32_t size = (uint32_t)bytes + *alignment;
    if (output_alignment != 0) *output += -*output & (output_alignment - 1);
    list = aero_audio_buffer(rdram, list, *output, 0, size - (size & 7) + 8);
    return aero_audio_command(rdram, list, AUDIO_LOAD, 0, loaded - *alignment);
}

static gpr render_raw_loop(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr output, int32_t samples, gpr list) {
    int32_t part = (int32_t)((uint32_t)MEM_W(DECODER_LOOP_END, filter) - (uint32_t)MEM_W(DECODER_SAMPLE, filter));
    uint32_t bytes = (uint32_t)part * 2;
    uint32_t alignment = 0;
    if (part > 0) {
        uint32_t target = (uint32_t)MEM_H(0, output);
        list = load_input(rdram, ctx, filter, (int32_t)bytes, list, &alignment, &target, 0);
    }
    MEM_H(0, output) = (int16_t)((uint32_t)MEM_H(0, output) + alignment);
    const int32_t start = MEM_W(DECODER_LOOP_START, filter);
    MEM_W(DECODER_SAMPLE, filter) = start;
    MEM_W(DECODER_INPUT, filter) = (int32_t)((uint32_t)MEM_W(WAVE_BASE, MEM_W(DECODER_WAVE, filter)) + (uint32_t)start * 2);
    uint32_t target = (uint32_t)MEM_H(0, output);
    while (part < samples) {
        target += bytes;
        samples = (int32_t)((uint32_t)samples - (uint32_t)part);
        advance_loop(rdram, filter);
        part = samples_before_loop(rdram, filter, samples);
        bytes = (uint32_t)part * 2;
        uint32_t loaded_at = target;
        list = load_input(rdram, ctx, filter, (int32_t)bytes, list, &alignment, &loaded_at, 8);
        if (alignment != 0 || loaded_at != target) {
            list = aero_audio_command(rdram, list, AUDIO_MOVE, loaded_at + alignment, aero_halves(target, bytes));
        }
    }
    MEM_W(DECODER_SAMPLE, filter) = (int32_t)((uint32_t)MEM_W(DECODER_SAMPLE, filter) + (uint32_t)samples);
    MEM_W(DECODER_INPUT, filter) = (int32_t)((uint32_t)MEM_W(DECODER_INPUT, filter) + (uint32_t)samples * 2);
    return list;
}

static gpr clear_output(uint8_t* rdram, gpr output, int32_t offset, uint32_t bytes, gpr list) {
    return aero_audio_command(rdram, list, AUDIO_CLEAR, (uint32_t)MEM_H(0, output) + (uint32_t)offset, bytes);
}

static gpr render_raw(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr output, int32_t samples, gpr list) {
    const gpr wave = MEM_W(DECODER_WAVE, filter);
    const int32_t bytes = (int32_t)((uint32_t)samples * 2);
    const uint32_t end = (uint32_t)MEM_W(DECODER_INPUT, filter) + (uint32_t)bytes;
    int32_t missing = (int32_t)(end - (uint32_t)MEM_W(WAVE_BASE, wave) - (uint32_t)MEM_W(WAVE_LENGTH, wave));
    if (missing < 0) missing = 0;
    if (missing > bytes) missing = bytes;
    if (missing < bytes) {
        uint32_t alignment = 0;
        if (samples > 0) {
            uint32_t target = (uint32_t)MEM_H(0, output);
            list = load_input(rdram, ctx, filter, bytes - missing, list, &alignment, &target, 0);
        }
        MEM_H(0, output) = (int16_t)((uint32_t)MEM_H(0, output) + alignment);
        MEM_W(DECODER_SAMPLE, filter) = (int32_t)((uint32_t)MEM_W(DECODER_SAMPLE, filter) + (uint32_t)samples);
        MEM_W(DECODER_INPUT, filter) = (int32_t)((uint32_t)MEM_W(DECODER_INPUT, filter) + (uint32_t)bytes);
    } else {
        MEM_W(DECODER_INPUT, filter) = (int32_t)end;
    }
    if (missing == 0) return list;
    const int32_t kept = (int32_t)((uint32_t)bytes - (uint32_t)missing);
    return clear_output(rdram, output, kept < 0 ? 0 : kept, (uint32_t)missing, list);
}

void aero_render_raw_wave(uint8_t* rdram, recomp_context* ctx) {
    const gpr filter = ctx->r4;
    const gpr output = ctx->r5;
    const int32_t samples = (int32_t)ctx->r6;
    gpr list = MEM_W(RENDER_COMMANDS, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0x50);
    if (samples != 0) {
        list = crosses_loop(rdram, filter, samples) ? render_raw_loop(rdram, ctx, filter, output, samples, list)
                                                    : render_raw(rdram, ctx, filter, output, samples, list);
    }
    ctx->r2 = list;
    ctx->r29 = caller_stack;
}

static gpr decoder_state_command(uint8_t* rdram, gpr list, uint32_t type, uint32_t parameter, gpr filter,
                                 int32_t field) {
    MEM_W(0, list) = (int32_t)(type << 24 | (parameter & 0xFFFFFFu));
    MEM_W(4, list) = (int32_t)((uint32_t)MEM_W(field, filter) & SEGMENT_MASK);
    return ADD32(list, COMMAND_SIZE);
}

static gpr load_codebook(uint8_t* rdram, gpr filter, gpr list) {
    MEM_W(0, list) = (int32_t)(AUDIO_LOAD_CODEBOOK << 24 | ((uint32_t)MEM_W(DECODER_BOOK_BYTES, filter) & 0xFFFFFFu));
    const uint32_t book = (uint32_t)MEM_W(WAVE_BOOK, MEM_W(DECODER_WAVE, filter)) + BOOK_ENTRIES;
    MEM_W(4, list) = (int32_t)(book & SEGMENT_MASK);
    return ADD32(list, COMMAND_SIZE);
}

static gpr decode_frames(uint8_t* rdram, recomp_context* ctx, gpr filter, int32_t bytes, int32_t samples,
                         int16_t output, int16_t input, uint32_t flags, gpr list) {
    uint32_t alignment = 0;
    if (bytes > 0) {
        uint32_t target = (uint32_t)input;
        list = load_input(rdram, ctx, filter, bytes, list, &alignment, &target, 0);
    }
    if (flags & DECODE_LOOP) {
        list = decoder_state_command(rdram, list, AUDIO_SET_LOOP, 0, filter, DECODER_LOOP_STATE);
    }
    list = aero_audio_buffer(rdram, list, (uint32_t)input + alignment, (uint32_t)output, (uint32_t)samples * 2);
    list = decoder_state_command(rdram, list, AUDIO_DECODE, (flags & 0xFF) << 16, filter, DECODER_STATE);
    MEM_W(DECODER_FIRST, filter) = 0;
    return list;
}

void aero_decode_frames(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    ctx->r2 = decode_frames(rdram, ctx, ctx->r18, (int32_t)ctx->r17, (int32_t)ctx->r22, (int16_t)ctx->r21,
                            (int16_t)ctx->r19, (uint32_t)ctx->r20, ctx->r16);
    ctx->r29 = caller_stack;
}

static int32_t frame_count(int32_t samples) { return (samples + FRAME_SAMPLES - 1) >> 4; }

static void skip_decoded_samples(uint8_t* rdram, gpr filter, gpr output) {
    const int32_t last = MEM_W(DECODER_LAST_SAMPLE, filter);
    const uint32_t skipped = last != 0 ? (uint32_t)last : FRAME_SAMPLES;
    MEM_H(0, output) = (int16_t)((uint32_t)MEM_H(0, output) + skipped * 2);
}

static void advance_decoder(uint8_t* rdram, gpr filter, int32_t samples, int32_t bytes) {
    MEM_W(DECODER_LAST_SAMPLE, filter) = (int32_t)((uint32_t)MEM_W(DECODER_LAST_SAMPLE, filter) + (uint32_t)samples) & 15;
    MEM_W(DECODER_SAMPLE, filter) = (int32_t)((uint32_t)MEM_W(DECODER_SAMPLE, filter) + (uint32_t)samples);
    MEM_W(DECODER_INPUT, filter) = (int32_t)((uint32_t)MEM_W(DECODER_INPUT, filter) + (uint32_t)bytes);
}

static int32_t undecoded_samples(int32_t samples, int32_t left) { return samples - left < 0 ? 0 : samples - left; }

static gpr decode_loop(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr output, int32_t samples, int32_t left,
                       gpr list) {
    int32_t part = (int32_t)((uint32_t)MEM_W(DECODER_LOOP_END, filter) - (uint32_t)MEM_W(DECODER_SAMPLE, filter));
    int32_t decoded = undecoded_samples(part, left);
    int32_t frames = frame_count(decoded);
    int32_t bytes = frames * FRAME_BYTES;
    list = decode_frames(rdram, ctx, filter, bytes, decoded, MEM_H(0, output), 0,
                         (uint32_t)MEM_W(DECODER_FIRST, filter), list);
    skip_decoded_samples(rdram, filter, output);

    const uint32_t start = (uint32_t)MEM_W(DECODER_LOOP_START, filter);
    const uint32_t base = (uint32_t)MEM_W(WAVE_BASE, MEM_W(DECODER_WAVE, filter));
    MEM_W(DECODER_LAST_SAMPLE, filter) = (int32_t)(start & 15);
    MEM_W(DECODER_INPUT, filter) = (int32_t)(base + (start >> 4) * FRAME_BYTES + FRAME_BYTES);
    MEM_W(DECODER_SAMPLE, filter) = (int32_t)start;
    uint32_t target = (uint32_t)MEM_H(0, output);
    while (part < samples) {
        const uint32_t decoded_at = ((uint32_t)(frames + 1) * 32 + target) & ~31u;
        target += (uint32_t)part * 2;
        samples -= part;
        advance_loop(rdram, filter);
        part = samples_before_loop(rdram, filter, samples);
        decoded = undecoded_samples(part + MEM_W(DECODER_LAST_SAMPLE, filter), FRAME_SAMPLES);
        frames = frame_count(decoded);
        bytes = frames * FRAME_BYTES;
        list = decode_frames(rdram, ctx, filter, bytes, decoded, (int16_t)decoded_at, 0,
                             (uint32_t)MEM_W(DECODER_FIRST, filter) | DECODE_LOOP, list);
        const uint32_t first = decoded_at + (uint32_t)MEM_W(DECODER_LAST_SAMPLE, filter) * 2;
        list = aero_audio_command(rdram, list, AUDIO_MOVE, first, aero_halves(target, (uint32_t)part * 2));
    }
    advance_decoder(rdram, filter, samples, bytes);
    return list;
}

static gpr decode_wave(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr output, int32_t samples, int32_t left,
                       gpr list) {
    const gpr wave = MEM_W(DECODER_WAVE, filter);
    const int32_t frames = frame_count(undecoded_samples(samples, left));
    const int32_t bytes = frames * FRAME_BYTES;
    const uint32_t end = (uint32_t)MEM_W(DECODER_INPUT, filter) + (uint32_t)bytes;
    int32_t missing_bytes = (int32_t)(end - (uint32_t)MEM_W(WAVE_BASE, wave) - (uint32_t)MEM_W(WAVE_LENGTH, wave));
    if (missing_bytes < 0) missing_bytes = 0;
    const int32_t available = frames * FRAME_SAMPLES + left;
    int32_t missing = missing_bytes / FRAME_BYTES * FRAME_SAMPLES;
    if (missing > available) missing = available;

    const int decodes = missing - (missing & 15) < samples;
    if (decodes) {
        list = decode_frames(rdram, ctx, filter, bytes - missing_bytes, frames * FRAME_SAMPLES - missing,
                             MEM_H(0, output), 0, (uint32_t)MEM_W(DECODER_FIRST, filter), list);
        skip_decoded_samples(rdram, filter, output);
        advance_decoder(rdram, filter, samples, bytes);
    } else {
        MEM_W(DECODER_LAST_SAMPLE, filter) = 0;
        MEM_W(DECODER_INPUT, filter) = (int32_t)end;
    }
    if (missing == 0) return list;
    MEM_W(DECODER_LAST_SAMPLE, filter) = 0;
    return clear_output(rdram, output, decodes ? (available - missing) * 2 : 0, (uint32_t)missing * 2, list);
}

void aero_render_decoder(uint8_t* rdram, recomp_context* ctx) {
    const gpr filter = ctx->r4;
    const gpr output = ctx->r5;
    const int32_t samples = (int32_t)ctx->r6;
    gpr list = MEM_W(RENDER_COMMANDS, ctx->r29);
    if (samples == 0) {
        ctx->r2 = list;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, 0xC8);
    list = load_codebook(rdram, filter, list);
    const int32_t last = MEM_W(DECODER_LAST_SAMPLE, filter);
    const int32_t left = last != 0 ? FRAME_SAMPLES - last : 0;
    list = crosses_loop(rdram, filter, samples) ? decode_loop(rdram, ctx, filter, output, samples, left, list)
                                                : decode_wave(rdram, ctx, filter, output, samples, left, list);
    ctx->r2 = list;
    ctx->r29 = caller_stack;
}

void aero_set_envelope_mixer(uint8_t* rdram, recomp_context* ctx) {
    const gpr filter = ctx->r4;
    const int32_t type = (int32_t)ctx->r5;
    const int32_t value = (int32_t)ctx->r6;
    const gpr source = MEM_W(FILTER_SOURCE, filter);
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    switch (type) {
        case FILTER_SET_SOURCE: MEM_W(FILTER_SOURCE, filter) = value; break;
        case FILTER_ADD_UPDATE: {
            const gpr last = MEM_W(ENVELOPE_LAST_UPDATE, filter);
            if (last != 0) MEM_W(0, last) = value;
            else MEM_W(ENVELOPE_UPDATES, filter) = value;
            MEM_W(ENVELOPE_LAST_UPDATE, filter) = value;
            break;
        }
        case FILTER_RESET:
            MEM_W(ENVELOPE_FIRST, filter) = 1;
            MEM_W(ENVELOPE_MOTION, filter) = 0;
            MEM_H(ENVELOPE_VOLUME, filter) = 1;
            if (source != 0) aero_filter_set(rdram, ctx, source, type, value);
            break;
        case FILTER_START:
            MEM_W(ENVELOPE_MOTION, filter) = 1;
            if (source != 0) aero_filter_set(rdram, ctx, source, type, value);
            break;
        default:
            if (source != 0) aero_filter_set(rdram, ctx, source, type, value);
            break;
    }
    ctx->r2 = 0;
    ctx->r29 = caller_stack;
}

static float volume_after(float volume, int32_t samples, int16_t rate, uint16_t fraction) {
    int32_t steps = samples >> 3;
    if (steps == 0) return volume;
    float ratio = ((float)((int32_t)rate << 16) + (float)fraction) / 65536.0f;
    float gain = 1.0f;
    for (int bit = 0; bit < 32; ++bit) {
        if (steps & 1) gain *= ratio;
        steps >>= 1;
        if (steps == 0) break;
        ratio *= ratio;
    }
    return volume * gain;
}

void aero_envelope_volume_after(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->f0.fl = volume_after(ctx->f12.fl, (int32_t)ctx->r4, (int16_t)ctx->r5, (uint16_t)ctx->r6);
}

static double split_exponent(double value, int32_t* exponent) {
    *exponent = 0;
    if (value == 0.0) return value;
    double mantissa = value > 0.0 ? value : -value;
    while (mantissa >= 1.0) {
        mantissa *= 0.5;
        ++*exponent;
    }
    while (mantissa < 0.5) {
        mantissa += mantissa;
        --*exponent;
    }
    return value > 0.0 ? mantissa : -mantissa;
}

void aero_split_exponent(uint8_t* rdram, recomp_context* ctx) {
    int32_t exponent;
    ctx->f0.d = split_exponent(ctx->f12.d, &exponent);
    MEM_W(0, ctx->r6) = exponent;
}

static double load_double(uint8_t* rdram, gpr base, int32_t offset) {
    const uint64_t bits = (uint64_t)(uint32_t)MEM_W(offset, base) << 32 | (uint32_t)MEM_W(offset + 4, base);
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static double base_two_logarithm(uint8_t* rdram, double value) {
    const gpr table = AERO_GUEST(0x80094B40u, 0x80092680u);
    int32_t exponent;
    const int32_t entry = TRUNC_W_D(split_exponent(value, &exponent) * 16.0) - 8;
    return (entry >= 0 && entry < 8 ? load_double(rdram, table, entry * 8) : 0.0) + (double)exponent;
}

static int16_t volume_rate(uint8_t* rdram, double current, double target, int32_t samples, uint16_t* fraction) {
    if (samples == 0) {
        *fraction = current <= target ? 0xFFFF : 0;
        return current <= target ? 0x7FFF : 0;
    }
    if (target < 1.0) target = 1.0;
    if (current <= 0.0) current = 1.0;
    int32_t power = TRUNC_W_D(1.0 / (double)samples * 1073741824.0);
    double factor = 1.0 + base_two_logarithm(rdram, target / current) * 0.6931471805599453 / 1073741824.0;
    double ratio = 1.0;
    while (power != 0) {
        if (power & 1) ratio *= factor;
        power >>= 1;
        factor *= factor;
    }
    ratio *= ratio;
    ratio *= ratio;
    ratio *= ratio;
    const int16_t rate = (int16_t)TRUNC_W_D(ratio);
    *fraction = (uint16_t)TRUNC_W_D((ratio - (double)(float)rate) * 65535.0);
    return rate;
}

void aero_envelope_volume_rate(uint8_t* rdram, recomp_context* ctx) {
    uint16_t fraction;
    ctx->r2 = volume_rate(rdram, ctx->f16.d, ctx->f14.d, (int32_t)ctx->r4, &fraction);
    MEM_H(0, ctx->r17) = (int16_t)fraction;
}

static int16_t equal_power(uint8_t* rdram, int32_t position) {
    return MEM_H(position * 2, AERO_GUEST(0x80094A40u, 0x80092580u));
}

static int16_t scaled_volume(int16_t gain, int16_t volume) { return (int16_t)((int32_t)gain * volume >> 15); }

static int16_t left_volume(uint8_t* rdram, gpr filter) {
    return scaled_volume(equal_power(rdram, MEM_H(ENVELOPE_PAN, filter)), MEM_H(ENVELOPE_VOLUME, filter));
}

static int16_t right_volume(uint8_t* rdram, gpr filter) {
    return scaled_volume(equal_power(rdram, 127 - MEM_H(ENVELOPE_PAN, filter)), MEM_H(ENVELOPE_VOLUME, filter));
}

static void set_effect_mix(uint8_t* rdram, gpr filter, int32_t mix) {
    MEM_H(ENVELOPE_DRY, filter) = equal_power(rdram, mix);
    MEM_H(ENVELOPE_WET, filter) = equal_power(rdram, 127 - mix);
}

static void start_ramp(uint8_t* rdram, gpr filter) {
    uint16_t fraction;
    const int32_t duration = MEM_W(ENVELOPE_DURATION, filter);
    const int16_t left = left_volume(rdram, filter);
    MEM_H(ENVELOPE_LEFT_TARGET, filter) = left;
    MEM_H(ENVELOPE_LEFT_RATE, filter) = volume_rate(rdram, MEM_H(ENVELOPE_LEFT, filter), left, duration, &fraction);
    MEM_H(ENVELOPE_LEFT_FRACTION, filter) = (int16_t)fraction;
    const int16_t right = right_volume(rdram, filter);
    MEM_H(ENVELOPE_RIGHT_TARGET, filter) = right;
    MEM_H(ENVELOPE_RIGHT_RATE, filter) = volume_rate(rdram, MEM_H(ENVELOPE_RIGHT, filter), right, duration, &fraction);
    MEM_H(ENVELOPE_RIGHT_FRACTION, filter) = (int16_t)fraction;
}

static gpr ramp_commands(uint8_t* rdram, gpr filter, gpr list) {
    enum { LEFT_CURRENT = 6, RIGHT_CURRENT = 4, LEFT_RAMP = 2, RIGHT_RAMP = 0, EFFECT_MIX = 8 };
    const struct { uint32_t flags; int32_t target, rate, fraction; } commands[] = {
        {LEFT_CURRENT, ENVELOPE_LEFT, -1, -1},
        {RIGHT_CURRENT, ENVELOPE_RIGHT, -1, -1},
        {LEFT_RAMP, ENVELOPE_LEFT_TARGET, ENVELOPE_LEFT_RATE, ENVELOPE_LEFT_FRACTION},
        {RIGHT_RAMP, ENVELOPE_RIGHT_TARGET, ENVELOPE_RIGHT_RATE, ENVELOPE_RIGHT_FRACTION},
        {EFFECT_MIX, ENVELOPE_DRY, -1, ENVELOPE_WET},
    };
    for (unsigned i = 0; i < sizeof(commands) / sizeof(commands[0]); ++i) {
        const uint32_t rate = commands[i].rate < 0 ? 0 : MEM_HU(commands[i].rate, filter);
        const uint32_t fraction = commands[i].fraction < 0 ? 0 : MEM_HU(commands[i].fraction, filter);
        list = aero_audio_command(rdram, list, AUDIO_SET_VOLUME,
                                  aero_halves(commands[i].flags, MEM_HU(commands[i].target, filter)),
                                  aero_halves(rate, fraction));
    }
    return list;
}

static gpr mix_part(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr input, gpr output, int32_t samples,
                    gpr offset, gpr list) {
    enum { ENVELOPE_CONTINUE = 8, ENVELOPE_RESTART = 9 };
    if (MEM_W(ENVELOPE_MOTION, filter) != 1 || samples == 0) return list;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    list = aero_filter_render(rdram, ctx, MEM_W(FILTER_SOURCE, filter), input, samples, offset, list);
    const uint32_t bytes = (uint32_t)samples * 2;
    const uint32_t target = (uint32_t)MEM_H(0, output);
    list = aero_audio_buffer(rdram, list, (uint32_t)MEM_H(0, input), target + BUFFER_LEFT, bytes);
    list = aero_audio_command(rdram, list, AUDIO_SET_BUFFER, aero_halves(8, target + BUFFER_RIGHT),
                              aero_halves(target + BUFFER_AUXILIARY_LEFT, target + BUFFER_AUXILIARY_RIGHT));
    uint32_t flags = ENVELOPE_CONTINUE;
    if (MEM_W(ENVELOPE_FIRST, filter) != 0) {
        MEM_W(ENVELOPE_FIRST, filter) = 0;
        start_ramp(rdram, filter);
        list = ramp_commands(rdram, filter, list);
        flags = ENVELOPE_RESTART;
    }
    list = aero_audio_memory_command(rdram, ctx, list, AUDIO_MIX_ENVELOPE, flags << 16, filter, ENVELOPE_STATE);
    MEM_H(0, input) = (int16_t)((uint32_t)MEM_H(0, input) + bytes);
    MEM_W(ENVELOPE_ELAPSED, filter) = (int32_t)((uint32_t)MEM_W(ENVELOPE_ELAPSED, filter) + (uint32_t)samples);
    ctx->r29 = caller_stack;
    return list;
}

void aero_mix_envelope_part(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = mix_part(rdram, ctx, ctx->r19, ctx->r22, ctx->r16, (int32_t)ctx->r21, ctx->r7, ctx->r8);
}

static void settle_ramp(uint8_t* rdram, gpr filter) {
    const int32_t duration = MEM_W(ENVELOPE_DURATION, filter);
    const int32_t elapsed = MEM_W(ENVELOPE_ELAPSED, filter);
    if (elapsed >= duration) {
        const int16_t left = left_volume(rdram, filter);
        const int16_t right = right_volume(rdram, filter);
        MEM_H(ENVELOPE_LEFT_TARGET, filter) = left;
        MEM_W(ENVELOPE_ELAPSED, filter) = duration;
        MEM_H(ENVELOPE_LEFT, filter) = left;
        MEM_H(ENVELOPE_RIGHT_TARGET, filter) = right;
        MEM_H(ENVELOPE_RIGHT, filter) = right;
    } else {
        MEM_H(ENVELOPE_LEFT, filter) =
            (int16_t)TRUNC_W_S(volume_after((float)MEM_H(ENVELOPE_LEFT, filter), elapsed,
                                            MEM_H(ENVELOPE_LEFT_RATE, filter), MEM_HU(ENVELOPE_LEFT_FRACTION, filter)));
        MEM_H(ENVELOPE_RIGHT, filter) =
            (int16_t)TRUNC_W_S(volume_after((float)MEM_H(ENVELOPE_RIGHT, filter), elapsed,
                                            MEM_H(ENVELOPE_RIGHT_RATE, filter), MEM_HU(ENVELOPE_RIGHT_FRACTION, filter)));
    }
    if (MEM_H(ENVELOPE_LEFT, filter) == 0) MEM_H(ENVELOPE_LEFT, filter) = 1;
    if (MEM_H(ENVELOPE_RIGHT, filter) == 0) MEM_H(ENVELOPE_RIGHT, filter) = 1;
}

enum {
    UPDATE_NEXT = 0x00,
    UPDATE_TIME = 0x04,
    UPDATE_TYPE = 0x08,
    UPDATE_FIXED_PITCH = 0x0A,
    UPDATE_VALUE = 0x0C,
    UPDATE_DURATION = 0x10,
    UPDATE_VOLUME = 0x10,
    UPDATE_PAN = 0x12,
    UPDATE_EFFECT = 0x13,
    UPDATE_ATTACK = 0x14,
    UPDATE_WAVE = 0x18,

    UPDATE_FREE = 0,
    UPDATE_SET_VOLUME = 11,
    UPDATE_SET_PAN = 12,
    UPDATE_START = 13,
    UPDATE_START_WAVE = 14,
    UPDATE_STOP = 15,
    UPDATE_SET_EFFECT = 16,
};

static int16_t squared_volume(int32_t volume) { return (int16_t)((int32_t)((uint32_t)volume * (uint32_t)volume) >> 15); }

static void start_wave(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr update, int32_t wave_field) {
    if (MEM_H(UPDATE_FIXED_PITCH, update) != 0) aero_filter_set(rdram, ctx, filter, FILTER_SET_FIXED_PITCH, 0);
    aero_filter_set(rdram, ctx, filter, FILTER_SET_WAVE, MEM_W(wave_field, update));
    aero_filter_set(rdram, ctx, filter, FILTER_START, 0);
}

static void start_voice(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr update) {
    start_wave(rdram, ctx, filter, update, UPDATE_WAVE);
    MEM_W(ENVELOPE_FIRST, filter) = 1;
    MEM_W(ENVELOPE_ELAPSED, filter) = 0;
    MEM_W(ENVELOPE_DURATION, filter) = MEM_W(UPDATE_ATTACK, update);
    MEM_H(ENVELOPE_VOLUME, filter) = squared_volume(MEM_H(UPDATE_VOLUME, update));
    MEM_H(ENVELOPE_PAN, filter) = MEM_BU(UPDATE_PAN, update);
    set_effect_mix(rdram, filter, MEM_BU(UPDATE_EFFECT, update));
    const int ramps = MEM_W(UPDATE_ATTACK, update) != 0;
    MEM_H(ENVELOPE_LEFT, filter) = ramps ? 1 : left_volume(rdram, filter);
    MEM_H(ENVELOPE_RIGHT, filter) = ramps ? 1 : right_volume(rdram, filter);
    const gpr source = MEM_W(FILTER_SOURCE, filter);
    if (source != 0) aero_filter_set(rdram, ctx, source, FILTER_SET_PITCH, MEM_W(UPDATE_VALUE, update));
}

static void change_ramp(uint8_t* rdram, gpr filter, gpr update) {
    const int32_t value = MEM_W(UPDATE_VALUE, update);
    settle_ramp(rdram, filter);
    switch (MEM_H(UPDATE_TYPE, update)) {
        case UPDATE_SET_PAN: MEM_H(ENVELOPE_PAN, filter) = (int16_t)value; break;
        case UPDATE_SET_VOLUME:
            MEM_W(ENVELOPE_ELAPSED, filter) = 0;
            MEM_H(ENVELOPE_VOLUME, filter) = squared_volume(value);
            MEM_W(ENVELOPE_DURATION, filter) = MEM_W(UPDATE_DURATION, update);
            break;
        case UPDATE_SET_EFFECT: set_effect_mix(rdram, filter, value); break;
        default: break;
    }
    MEM_W(ENVELOPE_FIRST, filter) = 1;
}

void aero_render_envelope_mixer(uint8_t* rdram, recomp_context* ctx) {
    enum { OUTPUT = 0x8E, INPUT = 0x9E, VOICE_OFFSET = 0xD8 };
    const uint32_t retire_voice = AERO_ADDR(0x80068050u, 0x80068AE0u);
    const uint32_t free_update = AERO_ADDR(0x800680E8u, 0x80068B78u);
    const gpr filter = ctx->r4;
    int32_t samples = (int32_t)ctx->r6;
    const gpr offset = ctx->r7;
    gpr list = MEM_W(RENDER_COMMANDS, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0xA8);
    const gpr input = ADD32(ctx->r29, INPUT);
    const gpr output = ADD32(ctx->r29, OUTPUT);
    MEM_H(0, output) = 0;
    MEM_H(0, input) = 0;
    uint32_t now = (uint32_t)offset;
    gpr update;
    while ((update = MEM_W(ENVELOPE_UPDATES, filter)) != 0) {
        const uint32_t time = (uint32_t)MEM_W(UPDATE_TIME, update);
        const int32_t part = (int32_t)(time - now);
        if (part > samples) break;
        now = time;
        const int16_t type = MEM_H(UPDATE_TYPE, update);
        switch (type) {
            case UPDATE_FREE:
                MEM_W(VOICE_OFFSET, MEM_W(UPDATE_VALUE, update)) = 0;
                aero_guest_call(rdram, ctx, retire_voice, MEM_W(0, SYNTHESIZER), MEM_W(UPDATE_VALUE, update), 0, 0);
                break;
            case UPDATE_START: start_voice(rdram, ctx, filter, update); break;
            case UPDATE_START_WAVE: start_wave(rdram, ctx, filter, update, UPDATE_VALUE); break;
            case UPDATE_SET_VOLUME:
            case UPDATE_SET_PAN:
            case UPDATE_SET_EFFECT:
                list = mix_part(rdram, ctx, filter, input, output, part, offset, list);
                change_ramp(rdram, filter, MEM_W(ENVELOPE_UPDATES, filter));
                break;
            case UPDATE_STOP:
                list = mix_part(rdram, ctx, filter, input, output, part, offset, list);
                aero_filter_set(rdram, ctx, filter, FILTER_RESET, 0);
                break;
            default: {
                list = mix_part(rdram, ctx, filter, input, output, part, offset, list);
                const gpr current = MEM_W(ENVELOPE_UPDATES, filter);
                aero_filter_set(rdram, ctx, filter, MEM_H(UPDATE_TYPE, current), MEM_W(UPDATE_VALUE, current));
                break;
            }
        }
        MEM_H(0, output) = (int16_t)((uint32_t)MEM_H(0, output) + (uint32_t)part * 2);
        samples = (int32_t)((uint32_t)samples - (uint32_t)part);
        const gpr finished = MEM_W(ENVELOPE_UPDATES, filter);
        const gpr next = MEM_W(UPDATE_NEXT, finished);
        MEM_W(ENVELOPE_UPDATES, filter) = (int32_t)next;
        if (next == 0) MEM_W(ENVELOPE_LAST_UPDATE, filter) = 0;
        aero_guest_call(rdram, ctx, free_update, finished, 0, 0, 0);
    }
    list = mix_part(rdram, ctx, filter, input, output, samples, offset, list);
    const int32_t duration = MEM_W(ENVELOPE_DURATION, filter);
    if (MEM_W(ENVELOPE_ELAPSED, filter) > duration) MEM_W(ENVELOPE_ELAPSED, filter) = duration;
    ctx->r2 = list;
    ctx->r29 = caller_stack;
}

static void init_filter(uint8_t* rdram, gpr filter, gpr render, gpr set, int32_t type) {
    MEM_W(FILTER_SOURCE, filter) = 0;
    MEM_W(FILTER_RENDER, filter) = (int32_t)render;
    MEM_W(FILTER_SET, filter) = (int32_t)set;
    MEM_H(FILTER_INPUT, filter) = 0;
    MEM_H(FILTER_OUTPUT, filter) = 0;
    MEM_W(FILTER_TYPE, filter) = type;
}

void aero_init_filter(uint8_t* rdram, recomp_context* ctx) {
    init_filter(rdram, ctx->r4, ctx->r5, ctx->r6, (int32_t)ctx->r7);
}

void aero_init_save_filter(uint8_t* rdram, recomp_context* ctx) {
    const gpr filter = ctx->r4;
    init_filter(rdram, filter, RENDER_SAVE, SET_SAVE, TYPE_SAVE);
    MEM_W(SAVE_OUTPUT, filter) = 0;
    MEM_W(SAVE_FIRST, filter) = 1;
}

static void init_bus(uint8_t* rdram, gpr bus, gpr sources, int32_t limit) {
    MEM_W(BUS_SOURCE_COUNT, bus) = 0;
    MEM_W(BUS_SOURCE_LIMIT, bus) = limit;
    MEM_W(BUS_SOURCES, bus) = (int32_t)sources;
}

void aero_init_main_bus(uint8_t* rdram, recomp_context* ctx) {
    init_filter(rdram, ctx->r4, RENDER_MAIN_BUS, SET_MAIN_BUS, TYPE_MAIN_BUS);
    init_bus(rdram, ctx->r4, ctx->r5, (int32_t)ctx->r6);
}

void aero_init_auxiliary_bus(uint8_t* rdram, recomp_context* ctx) {
    init_filter(rdram, ctx->r4, RENDER_AUXILIARY_BUS, SET_AUXILIARY_BUS, TYPE_AUXILIARY_BUS);
    init_bus(rdram, ctx->r4, ctx->r5, (int32_t)ctx->r6);
}

void aero_init_resampler(uint8_t* rdram, recomp_context* ctx) {
    const gpr filter = ctx->r4;
    const gpr heap = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    init_filter(rdram, filter, RENDER_RESAMPLER, SET_RESAMPLER, TYPE_RESAMPLER);
    MEM_W(RESAMPLER_STATE, filter) = (int32_t)aero_audio_allocate(rdram, ctx, heap, 1, STATE_BYTES);
    MEM_W(RESAMPLER_FIRST, filter) = 1;
    MEM_W(RESAMPLER_MOTION, filter) = 0;
    MEM_W(RESAMPLER_FIXED_PITCH, filter) = 0;
    MEM_W(RESAMPLER_UPDATES, filter) = 0;
    MEM_W(RESAMPLER_LAST_UPDATE, filter) = 0;
    aero_guest_store_f32(rdram, filter, RESAMPLER_FRACTION, 0.0f);
    aero_guest_store_f32(rdram, filter, RESAMPLER_RATIO, 1.0f);
    ctx->r29 = caller_stack;
}

void aero_init_decoder(uint8_t* rdram, recomp_context* ctx) {
    const gpr filter = ctx->r4;
    const gpr create_dma = ctx->r5;
    const gpr heap = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    init_filter(rdram, filter, RENDER_DECODER, SET_DECODER, TYPE_DECODER);
    MEM_W(DECODER_STATE, filter) = (int32_t)aero_audio_allocate(rdram, ctx, heap, 1, STATE_BYTES);
    MEM_W(DECODER_LOOP_STATE, filter) = (int32_t)aero_audio_allocate(rdram, ctx, heap, 1, STATE_BYTES);
    MEM_W(DECODER_DMA, filter) =
        (int32_t)aero_guest_result(rdram, ctx, create_dma, ADD32(filter, DECODER_DMA_STATE), 0, 0, 0);
    MEM_W(DECODER_LAST_SAMPLE, filter) = 0;
    MEM_W(DECODER_FIRST, filter) = 1;
    MEM_W(DECODER_INPUT, filter) = 0;
    ctx->r29 = caller_stack;
}

void aero_init_envelope_mixer(uint8_t* rdram, recomp_context* ctx) {
    static const uint8_t cleared_words[] = {ENVELOPE_MOTION, ENVELOPE_ELAPSED, ENVELOPE_DURATION,
                                            ENVELOPE_UPDATES, ENVELOPE_LAST_UPDATE, ENVELOPE_OFFSET};
    static const uint8_t cleared_halves[] = {ENVELOPE_DRY, ENVELOPE_WET, ENVELOPE_LEFT_FRACTION, ENVELOPE_PAN};
    static const uint8_t unit_halves[] = {ENVELOPE_VOLUME, ENVELOPE_LEFT_TARGET, ENVELOPE_RIGHT_TARGET,
                                          ENVELOPE_LEFT, ENVELOPE_RIGHT, ENVELOPE_LEFT_RATE};
    const gpr filter = ctx->r4;
    const gpr heap = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    init_filter(rdram, filter, RENDER_ENVELOPE, SET_ENVELOPE, TYPE_ENVELOPE);
    MEM_W(ENVELOPE_STATE, filter) = (int32_t)aero_audio_allocate(rdram, ctx, heap, 1, ENVELOPE_STATE_BYTES);
    MEM_W(ENVELOPE_FIRST, filter) = 1;
    for (unsigned i = 0; i < sizeof(cleared_words); ++i) MEM_W(cleared_words[i], filter) = 0;
    for (unsigned i = 0; i < sizeof(cleared_halves); ++i) MEM_H(cleared_halves[i], filter) = 0;
    for (unsigned i = 0; i < sizeof(unit_halves); ++i) MEM_H(unit_halves[i], filter) = 1;
    ctx->r29 = caller_stack;
}

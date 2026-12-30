#include "aero_audio_commands.h"

enum {
    DECODER_STATE = 0x14,
    DECODER_LOOP_STATE = 0x18,
    DECODER_LOOP_START = 0x1C,
    DECODER_LOOP_END = 0x20,
    DECODER_LOOP_COUNT = 0x24,
    DECODER_WAVE_TABLE = 0x28,
    DECODER_BOOK_BYTES = 0x2C,
    DECODER_DMA = 0x30,
    DECODER_DMA_STATE = 0x34,
    DECODER_SAMPLE = 0x38,
    DECODER_LAST_SAMPLE = 0x3C,
    DECODER_FIRST = 0x40,
    DECODER_INPUT = 0x44,
    DECODER_STATE_BYTES = 0x20,

    MIXER_STATE = 0x14,
    MIXER_PAN = 0x18,
    MIXER_VOLUME = 0x1A,
    MIXER_LEFT = 0x1C,
    MIXER_RIGHT = 0x1E,
    MIXER_DRY = 0x20,
    MIXER_WET = 0x22,
    MIXER_LEFT_FRACTION = 0x24,
    MIXER_LEFT_RATE = 0x26,
    MIXER_LEFT_TARGET = 0x28,
    MIXER_RIGHT_FRACTION = 0x2A,
    MIXER_RIGHT_RATE = 0x2C,
    MIXER_RIGHT_TARGET = 0x2E,
    MIXER_ELAPSED = 0x30,
    MIXER_DURATION = 0x34,
    MIXER_FIRST = 0x38,
    MIXER_UPDATE_HEAD = 0x3C,
    MIXER_UPDATE_TAIL = 0x40,
    MIXER_SOURCES = 0x44,
    MIXER_MOTION = 0x48,
    MIXER_STATE_BYTES = 0x50,

    BOOK_ORDER = 0x00,
    BOOK_PREDICTOR_COUNT = 0x04,
    BOOK_ENTRIES = 0x08,
    BOOK_ENTRY_SIZE_SHIFT = 4,
    LOOP_START = 0x00,
    LOOP_END = 0x04,
    LOOP_COUNT = 0x08,
    LOOP_STATE = 0x0C,
    LOOP_FOREVER = -1,

    FRAME_SAMPLES = 16,
    FRAME_SAMPLES_SHIFT = 4,
    FRAME_SAMPLES_MASK = 15,
    FRAME_BYTES = 9,
    FRAME_DECODED_BYTES = FRAME_SAMPLES * SAMPLE_BYTES,
    DMA_ALIGNMENT = 8,
    DMA_ALIGNMENT_MASK = 7,
    PHYSICAL_ADDRESS_MASK = 0x1FFFFFFF,
};

static gpr append_source(uint8_t* rdram, gpr bus, int32_t type, int32_t source) {
    if (type == FILTER_ADD_SOURCE) {
        const int32_t count = MEM_W(MAIN_BUS_SOURCE_COUNT, bus);
        ELEMENT_W(MEM_W(MAIN_BUS_SOURCES, bus), count) = source;
        MEM_W(MAIN_BUS_SOURCE_COUNT, bus) = MEM_W(MAIN_BUS_SOURCE_COUNT, bus) + 1;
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
    const uint32_t bytes = (uint32_t)samples * SAMPLE_BYTES;
    const gpr sources = MEM_W(MAIN_BUS_SOURCES, bus);
    gpr list = MEM_W(RENDER_COMMANDS, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0x48);
    list = aero_audio_clear(rdram, list, BUFFER_LEFT, bytes);
    list = aero_audio_clear(rdram, list, BUFFER_RIGHT, bytes);
    for (int32_t i = 0; i < MEM_W(MAIN_BUS_SOURCE_COUNT, bus); ++i) {
        list = aero_filter_render(rdram, ctx, ELEMENT_W(sources, i), buffer, samples, offset, list);
        list = aero_audio_set_buffer(rdram, list, 0, 0, bytes);
        list = aero_audio_mix(rdram, list, UNITY, BUFFER_AUXILIARY_LEFT, BUFFER_LEFT);
        list = aero_audio_mix(rdram, list, UNITY, BUFFER_AUXILIARY_RIGHT, BUFFER_RIGHT);
    }
    ctx->r2 = list;
    ctx->r29 = caller_stack;
}

void aero_render_auxiliary_bus(uint8_t* rdram, recomp_context* ctx) {
    const gpr bus = ctx->r4;
    const gpr buffer = ctx->r5;
    const int32_t samples = (int32_t)ctx->r6;
    const gpr offset = ctx->r7;
    const uint32_t bytes = (uint32_t)samples * SAMPLE_BYTES;
    const gpr sources = MEM_W(MAIN_BUS_SOURCES, bus);
    gpr list = MEM_W(RENDER_COMMANDS, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    list = aero_audio_clear(rdram, list, BUFFER_AUXILIARY_LEFT, bytes);
    list = aero_audio_clear(rdram, list, BUFFER_AUXILIARY_RIGHT, bytes);
    for (int32_t i = 0; i < MEM_W(MAIN_BUS_SOURCE_COUNT, bus); ++i) {
        list = aero_filter_render(rdram, ctx, ELEMENT_W(sources, i), buffer, samples, offset, list);
    }
    ctx->r2 = list;
    ctx->r29 = caller_stack;
}

void aero_set_save_filter(uint8_t* rdram, recomp_context* ctx) {
    const int32_t type = (int32_t)ctx->r5;
    if (type == FILTER_SET_SOURCE) MEM_W(FILTER_SOURCE, ctx->r4) = (int32_t)ctx->r6;
    else if (type == FILTER_SET_DRAM) MEM_W(SAVE_OUTPUT, ctx->r4) = (int32_t)ctx->r6;
    ctx->r2 = 0;
}

void aero_render_save_filter(uint8_t* rdram, recomp_context* ctx) {
    const gpr filter = ctx->r4;
    const uint32_t samples = (uint32_t)ctx->r6;
    const gpr commands = MEM_W(RENDER_COMMANDS, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    gpr list =
        aero_filter_render(rdram, ctx, MEM_W(FILTER_SOURCE, filter), ctx->r5, (int32_t)samples, ctx->r7, commands);
    list = aero_audio_set_buffer(rdram, list, 0, 0, samples * SAMPLE_BYTES);
    list = aero_audio_interleave(rdram, list, BUFFER_LEFT, BUFFER_RIGHT);
    list = aero_audio_set_buffer(rdram, list, 0, 0, samples * STEREO_SAMPLE_BYTES);
    POINTEE_W(list) = (int32_t)aero_audio_header(AUDIO_SAVE, 0);
    MEM_W(AUDIO_COMMAND_OPERAND, list) = MEM_W(SAVE_OUTPUT, filter);
    ctx->r2 = ADD32(list, AUDIO_COMMAND_SIZE);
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
            MEM_W(RESAMPLER_UNITY_PITCH, filter) = 0;
            aero_guest_store_f32(rdram, filter, RESAMPLER_FRACTION, 0.0f);
            if (source != 0) aero_filter_set(rdram, ctx, source, FILTER_RESET, 0);
            break;
        case FILTER_START:
            MEM_W(RESAMPLER_MOTION, filter) = 1;
            if (source != 0) aero_filter_set(rdram, ctx, source, FILTER_START, 0);
            break;
        case FILTER_SET_PITCH: MEM_W(RESAMPLER_RATIO, filter) = value; break;
        case FILTER_SET_UNITY_PITCH: MEM_W(RESAMPLER_UNITY_PITCH, filter) = 1; break;
        default:
            if (source != 0) aero_filter_set(rdram, ctx, source, type, value);
            break;
    }
    ctx->r2 = 0;
    ctx->r29 = caller_stack;
}

void aero_render_resampler(uint8_t* rdram, recomp_context* ctx) {
    enum { INPUT = 0x46 };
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
    POINTEE_H(input) = BUFFER_DECODED;
    if (MEM_W(RESAMPLER_UNITY_PITCH, filter) != 0) {
        list = aero_filter_render(rdram, ctx, source, input, samples, offset, list);
        list = aero_audio_move(rdram, list, (uint32_t)POINTEE_H(input), (uint32_t)POINTEE_H(output),
                               (uint32_t)samples * SAMPLE_BYTES);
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
        list = aero_audio_set_buffer(rdram, list, (uint32_t)POINTEE_H(input), (uint32_t)POINTEE_H(output),
                                 (uint32_t)samples * SAMPLE_BYTES);
        const uint32_t flags = (uint32_t)MEM_W(RESAMPLER_FIRST, filter) & AUDIO_FLAGS_MASK;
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
        const gpr wave = MEM_W(DECODER_WAVE_TABLE, filter);
        MEM_W(DECODER_LAST_SAMPLE, filter) = 0;
        MEM_W(DECODER_FIRST, filter) = 1;
        MEM_W(DECODER_SAMPLE, filter) = 0;
        if (wave != 0) {
            MEM_W(DECODER_INPUT, filter) = MEM_W(WAVE_TABLE_BASE, wave);
            const uint32_t format = MEM_BU(WAVE_TABLE_TYPE, wave);
            const gpr loop = MEM_W(WAVE_TABLE_LOOP, wave);
            if ((format == WAVE_TYPE_ADPCM || format == WAVE_TYPE_RAW) && loop != 0) {
                MEM_W(DECODER_LOOP_COUNT, filter) = MEM_W(LOOP_COUNT, loop);
            }
        }
    } else if (type == FILTER_SET_WAVE_TABLE) {
        const gpr wave = ctx->r6;
        MEM_W(DECODER_WAVE_TABLE, filter) = (int32_t)wave;
        MEM_W(DECODER_SAMPLE, filter) = 0;
        MEM_W(DECODER_INPUT, filter) = MEM_W(WAVE_TABLE_BASE, wave);
        const uint32_t format = MEM_BU(WAVE_TABLE_TYPE, wave);
        if (format == WAVE_TYPE_ADPCM) {
            MEM_W(FILTER_HANDLER, filter) = (int32_t)AERO_ENTRY(aero_render_decoder);
            MEM_W(WAVE_TABLE_LENGTH, wave) = MEM_W(WAVE_TABLE_LENGTH, wave) / FRAME_BYTES * FRAME_BYTES;
            const gpr book = MEM_W(WAVE_TABLE_BOOK, wave);
            MEM_W(DECODER_BOOK_BYTES, filter) = (int32_t)(
                ((uint32_t)MEM_W(BOOK_ORDER, book) << BOOK_ENTRY_SIZE_SHIFT) *
                (uint32_t)MEM_W(BOOK_PREDICTOR_COUNT, book));
        } else if (format == WAVE_TYPE_RAW) {
            MEM_W(FILTER_HANDLER, filter) = (int32_t)AERO_ENTRY(aero_render_raw_wave);
        }
        if (format == WAVE_TYPE_ADPCM || format == WAVE_TYPE_RAW) {
            const gpr loop = MEM_W(WAVE_TABLE_LOOP, wave);
            MEM_W(DECODER_LOOP_START, filter) = loop != 0 ? MEM_W(LOOP_START, loop) : 0;
            MEM_W(DECODER_LOOP_END, filter) = loop != 0 ? MEM_W(LOOP_END, loop) : 0;
            MEM_W(DECODER_LOOP_COUNT, filter) = loop != 0 ? MEM_W(LOOP_COUNT, loop) : 0;
            if (loop != 0 && format == WAVE_TYPE_ADPCM) {
                aero_guest_call(rdram, ctx, AERO_ENTRY(aero_copy_audio_bytes), ADD32(loop, LOOP_STATE),
                                MEM_W(DECODER_LOOP_STATE, filter), DECODER_STATE_BYTES, 0);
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
    *alignment = loaded & DMA_ALIGNMENT_MASK;
    const uint32_t size = (uint32_t)bytes + *alignment;
    if (output_alignment != 0) *output += -*output & (output_alignment - 1);
    list = aero_audio_set_buffer(rdram, list, *output, 0, size - (size & DMA_ALIGNMENT_MASK) + DMA_ALIGNMENT);
    return aero_audio_load_physical(rdram, list, loaded - *alignment);
}

static gpr render_raw_loop(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr output, int32_t samples, gpr list) {
    int32_t part = (int32_t)((uint32_t)MEM_W(DECODER_LOOP_END, filter) - (uint32_t)MEM_W(DECODER_SAMPLE, filter));
    uint32_t bytes = (uint32_t)part * SAMPLE_BYTES;
    uint32_t alignment = 0;
    if (part > 0) {
        uint32_t target = (uint32_t)POINTEE_H(output);
        list = load_input(rdram, ctx, filter, (int32_t)bytes, list, &alignment, &target, 0);
    }
    POINTEE_H(output) = (int16_t)((uint32_t)POINTEE_H(output) + alignment);
    const int32_t start = MEM_W(DECODER_LOOP_START, filter);
    MEM_W(DECODER_SAMPLE, filter) = start;
    MEM_W(DECODER_INPUT, filter) =
        (int32_t)((uint32_t)MEM_W(WAVE_TABLE_BASE, MEM_W(DECODER_WAVE_TABLE, filter)) + (uint32_t)start * SAMPLE_BYTES);
    uint32_t target = (uint32_t)POINTEE_H(output);
    while (part < samples) {
        target += bytes;
        samples = (int32_t)((uint32_t)samples - (uint32_t)part);
        advance_loop(rdram, filter);
        part = samples_before_loop(rdram, filter, samples);
        bytes = (uint32_t)part * SAMPLE_BYTES;
        uint32_t loaded_at = target;
        list = load_input(rdram, ctx, filter, (int32_t)bytes, list, &alignment, &loaded_at, DMA_ALIGNMENT);
        if (alignment != 0 || loaded_at != target) {
            list = aero_audio_move(rdram, list, loaded_at + alignment, target, bytes);
        }
    }
    MEM_W(DECODER_SAMPLE, filter) = (int32_t)((uint32_t)MEM_W(DECODER_SAMPLE, filter) + (uint32_t)samples);
    MEM_W(DECODER_INPUT, filter) = (int32_t)((uint32_t)MEM_W(DECODER_INPUT, filter) + (uint32_t)samples * SAMPLE_BYTES);
    return list;
}

static gpr clear_output(uint8_t* rdram, gpr output, int32_t offset, uint32_t bytes, gpr list) {
    return aero_audio_clear(rdram, list, (uint32_t)POINTEE_H(output) + (uint32_t)offset, bytes);
}

static gpr render_raw(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr output, int32_t samples, gpr list) {
    const gpr wave = MEM_W(DECODER_WAVE_TABLE, filter);
    const int32_t bytes = (int32_t)((uint32_t)samples * SAMPLE_BYTES);
    const uint32_t end = (uint32_t)MEM_W(DECODER_INPUT, filter) + (uint32_t)bytes;
    int32_t missing =
        (int32_t)(end - (uint32_t)MEM_W(WAVE_TABLE_BASE, wave) - (uint32_t)MEM_W(WAVE_TABLE_LENGTH, wave));
    if (missing < 0) missing = 0;
    if (missing > bytes) missing = bytes;
    if (missing < bytes) {
        uint32_t alignment = 0;
        if (samples > 0) {
            uint32_t target = (uint32_t)POINTEE_H(output);
            list = load_input(rdram, ctx, filter, bytes - missing, list, &alignment, &target, 0);
        }
        POINTEE_H(output) = (int16_t)((uint32_t)POINTEE_H(output) + alignment);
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
    POINTEE_W(list) = (int32_t)aero_audio_header(type, parameter);
    MEM_W(AUDIO_COMMAND_OPERAND, list) = (int32_t)((uint32_t)MEM_W(field, filter) & PHYSICAL_ADDRESS_MASK);
    return ADD32(list, AUDIO_COMMAND_SIZE);
}

static gpr load_codebook(uint8_t* rdram, gpr filter, gpr list) {
    POINTEE_W(list) = (int32_t)aero_audio_header(AUDIO_LOAD_CODEBOOK, (uint32_t)MEM_W(DECODER_BOOK_BYTES, filter));
    const uint32_t book = (uint32_t)MEM_W(WAVE_TABLE_BOOK, MEM_W(DECODER_WAVE_TABLE, filter)) + BOOK_ENTRIES;
    MEM_W(AUDIO_COMMAND_OPERAND, list) = (int32_t)(book & PHYSICAL_ADDRESS_MASK);
    return ADD32(list, AUDIO_COMMAND_SIZE);
}

static gpr decode_frames(uint8_t* rdram, recomp_context* ctx, gpr filter, int32_t bytes, int32_t samples,
                         int16_t output, int16_t input, uint32_t flags, gpr list) {
    uint32_t alignment = 0;
    if (bytes > 0) {
        uint32_t target = (uint32_t)input;
        list = load_input(rdram, ctx, filter, bytes, list, &alignment, &target, 0);
    }
    if (flags & AUDIO_FLAG_LOOP) {
        list = decoder_state_command(rdram, list, AUDIO_SET_LOOP, 0, filter, DECODER_LOOP_STATE);
    }
    list = aero_audio_set_buffer(rdram, list, (uint32_t)input + alignment, (uint32_t)output,
                                 (uint32_t)samples * SAMPLE_BYTES);
    list = decoder_state_command(rdram, list, AUDIO_DECODE, (flags & AUDIO_FLAGS_MASK) << 16, filter, DECODER_STATE);
    MEM_W(DECODER_FIRST, filter) = 0;
    return list;
}

void aero_decode_frames(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    ctx->r2 = decode_frames(rdram, ctx, ctx->r18, (int32_t)ctx->r17, (int32_t)ctx->r22, (int16_t)ctx->r21,
                            (int16_t)ctx->r19, (uint32_t)ctx->r20, ctx->r16);
    ctx->r29 = caller_stack;
}

static int32_t frame_count(int32_t samples) { return (samples + FRAME_SAMPLES - 1) >> FRAME_SAMPLES_SHIFT; }

static void skip_decoded_samples(uint8_t* rdram, gpr filter, gpr output) {
    const int32_t last = MEM_W(DECODER_LAST_SAMPLE, filter);
    const uint32_t skipped = last != 0 ? (uint32_t)last : FRAME_SAMPLES;
    POINTEE_H(output) = (int16_t)((uint32_t)POINTEE_H(output) + skipped * SAMPLE_BYTES);
}

static void advance_decoder(uint8_t* rdram, gpr filter, int32_t samples, int32_t bytes) {
    MEM_W(DECODER_LAST_SAMPLE, filter) =
        (int32_t)((uint32_t)MEM_W(DECODER_LAST_SAMPLE, filter) + (uint32_t)samples) & FRAME_SAMPLES_MASK;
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
    list = decode_frames(rdram, ctx, filter, bytes, decoded, POINTEE_H(output), 0,
                         (uint32_t)MEM_W(DECODER_FIRST, filter), list);
    skip_decoded_samples(rdram, filter, output);

    const uint32_t start = (uint32_t)MEM_W(DECODER_LOOP_START, filter);
    const uint32_t base = (uint32_t)MEM_W(WAVE_TABLE_BASE, MEM_W(DECODER_WAVE_TABLE, filter));
    MEM_W(DECODER_LAST_SAMPLE, filter) = (int32_t)(start & FRAME_SAMPLES_MASK);
    MEM_W(DECODER_INPUT, filter) = (int32_t)(base + (start >> FRAME_SAMPLES_SHIFT) * FRAME_BYTES + FRAME_BYTES);
    MEM_W(DECODER_SAMPLE, filter) = (int32_t)start;
    uint32_t target = (uint32_t)POINTEE_H(output);
    while (part < samples) {
        const uint32_t decoded_at =
            ((uint32_t)(frames + 1) * FRAME_DECODED_BYTES + target) & ~(FRAME_DECODED_BYTES - 1u);
        target += (uint32_t)part * SAMPLE_BYTES;
        samples -= part;
        advance_loop(rdram, filter);
        part = samples_before_loop(rdram, filter, samples);
        decoded = undecoded_samples(part + MEM_W(DECODER_LAST_SAMPLE, filter), FRAME_SAMPLES);
        frames = frame_count(decoded);
        bytes = frames * FRAME_BYTES;
        list = decode_frames(rdram, ctx, filter, bytes, decoded, (int16_t)decoded_at, 0,
                             (uint32_t)MEM_W(DECODER_FIRST, filter) | AUDIO_FLAG_LOOP, list);
        const uint32_t first = decoded_at + (uint32_t)MEM_W(DECODER_LAST_SAMPLE, filter) * SAMPLE_BYTES;
        list = aero_audio_move(rdram, list, first, target, (uint32_t)part * SAMPLE_BYTES);
    }
    advance_decoder(rdram, filter, samples, bytes);
    return list;
}

static gpr decode_wave(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr output, int32_t samples, int32_t left,
                       gpr list) {
    const gpr wave = MEM_W(DECODER_WAVE_TABLE, filter);
    const int32_t frames = frame_count(undecoded_samples(samples, left));
    const int32_t bytes = frames * FRAME_BYTES;
    const uint32_t end = (uint32_t)MEM_W(DECODER_INPUT, filter) + (uint32_t)bytes;
    int32_t missing_bytes =
        (int32_t)(end - (uint32_t)MEM_W(WAVE_TABLE_BASE, wave) - (uint32_t)MEM_W(WAVE_TABLE_LENGTH, wave));
    if (missing_bytes < 0) missing_bytes = 0;
    const int32_t available = frames * FRAME_SAMPLES + left;
    int32_t missing = missing_bytes / FRAME_BYTES * FRAME_SAMPLES;
    if (missing > available) missing = available;

    const int decodes = missing - (missing & FRAME_SAMPLES_MASK) < samples;
    if (decodes) {
        list = decode_frames(rdram, ctx, filter, bytes - missing_bytes, frames * FRAME_SAMPLES - missing,
                             POINTEE_H(output), 0, (uint32_t)MEM_W(DECODER_FIRST, filter), list);
        skip_decoded_samples(rdram, filter, output);
        advance_decoder(rdram, filter, samples, bytes);
    } else {
        MEM_W(DECODER_LAST_SAMPLE, filter) = 0;
        MEM_W(DECODER_INPUT, filter) = (int32_t)end;
    }
    if (missing == 0) return list;
    MEM_W(DECODER_LAST_SAMPLE, filter) = 0;
    return clear_output(rdram, output, decodes ? (available - missing) * SAMPLE_BYTES : 0,
                        (uint32_t)missing * SAMPLE_BYTES, list);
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
            const gpr last = MEM_W(MIXER_UPDATE_TAIL, filter);
            if (last != 0) MEM_W(PARAMETER_NEXT, last) = value;
            else MEM_W(MIXER_UPDATE_HEAD, filter) = value;
            MEM_W(MIXER_UPDATE_TAIL, filter) = value;
            break;
        }
        case FILTER_RESET:
            MEM_W(MIXER_FIRST, filter) = 1;
            MEM_W(MIXER_MOTION, filter) = 0;
            MEM_H(MIXER_VOLUME, filter) = 1;
            if (source != 0) aero_filter_set(rdram, ctx, source, type, value);
            break;
        case FILTER_START:
            MEM_W(MIXER_MOTION, filter) = 1;
            if (source != 0) aero_filter_set(rdram, ctx, source, type, value);
            break;
        default:
            if (source != 0) aero_filter_set(rdram, ctx, source, type, value);
            break;
    }
    ctx->r2 = 0;
    ctx->r29 = caller_stack;
}

enum { RAMP_STEP_SHIFT = 3, HALF_BITS = 16 };

static float volume_after(float volume, int32_t samples, int16_t rate, uint16_t fraction) {
    int32_t steps = samples >> RAMP_STEP_SHIFT;
    if (steps == 0) return volume;
    float ratio = ((float)((int32_t)rate << HALF_BITS) + (float)fraction) / 65536.0f;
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
    POINTEE_W(ctx->r6) = exponent;
}

enum { DOUBLE_LOW_WORD = 4, DOUBLE_BYTES = 8 };

static double load_double(uint8_t* rdram, gpr base, int32_t offset) {
    const uint64_t bits =
        (uint64_t)(uint32_t)MEM_W(offset, base) << 32 | (uint32_t)MEM_W(offset + DOUBLE_LOW_WORD, base);
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static double base_two_logarithm(uint8_t* rdram, double value) {
    enum { STEPS_PER_UNIT = 16, FIRST_ENTRY = STEPS_PER_UNIT / 2, ENTRY_COUNT = 8 };
    int32_t exponent;
    const int32_t entry = TRUNC_W_D(split_exponent(value, &exponent) * (double)STEPS_PER_UNIT) - FIRST_ENTRY;
    return (entry >= 0 && entry < ENTRY_COUNT ? load_double(rdram, BASE_TWO_LOGARITHMS, entry * DOUBLE_BYTES) : 0.0) +
           (double)exponent;
}

static const double natural_logarithm_of_two = 0.6931471805599453;
static const double power_steps = 1073741824.0;

static int16_t volume_rate(uint8_t* rdram, double current, double target, int32_t samples, uint16_t* fraction) {
    if (samples == 0) {
        *fraction = current <= target ? 0xFFFF : 0;
        return current <= target ? 0x7FFF : 0;
    }
    if (target < 1.0) target = 1.0;
    if (current <= 0.0) current = 1.0;
    int32_t power = TRUNC_W_D(1.0 / (double)samples * power_steps);
    double factor = 1.0 + base_two_logarithm(rdram, target / current) * natural_logarithm_of_two / power_steps;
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
    POINTEE_H(ctx->r17) = (int16_t)fraction;
}

static int16_t equal_power(uint8_t* rdram, int32_t position) {
    return ELEMENT_H(EQUAL_POWER_GAINS, position);
}

static int16_t scaled_volume(int16_t gain, int16_t volume) { return (int16_t)((int32_t)gain * volume >> 15); }

static int16_t left_volume(uint8_t* rdram, gpr filter) {
    return scaled_volume(equal_power(rdram, MEM_H(MIXER_PAN, filter)), MEM_H(MIXER_VOLUME, filter));
}

static int16_t right_volume(uint8_t* rdram, gpr filter) {
    return scaled_volume(equal_power(rdram, MIDI_VALUE_MAXIMUM - MEM_H(MIXER_PAN, filter)),
                         MEM_H(MIXER_VOLUME, filter));
}

static void set_effect_mix(uint8_t* rdram, gpr filter, int32_t mix) {
    MEM_H(MIXER_DRY, filter) = equal_power(rdram, mix);
    MEM_H(MIXER_WET, filter) = equal_power(rdram, MIDI_VALUE_MAXIMUM - mix);
}

static void start_ramp(uint8_t* rdram, gpr filter) {
    uint16_t fraction;
    const int32_t duration = MEM_W(MIXER_DURATION, filter);
    const int16_t left = left_volume(rdram, filter);
    MEM_H(MIXER_LEFT_TARGET, filter) = left;
    MEM_H(MIXER_LEFT_RATE, filter) = volume_rate(rdram, MEM_H(MIXER_LEFT, filter), left, duration, &fraction);
    MEM_H(MIXER_LEFT_FRACTION, filter) = (int16_t)fraction;
    const int16_t right = right_volume(rdram, filter);
    MEM_H(MIXER_RIGHT_TARGET, filter) = right;
    MEM_H(MIXER_RIGHT_RATE, filter) = volume_rate(rdram, MEM_H(MIXER_RIGHT, filter), right, duration, &fraction);
    MEM_H(MIXER_RIGHT_FRACTION, filter) = (int16_t)fraction;
}

static gpr ramp_commands(uint8_t* rdram, gpr filter, gpr list) {
    enum {
        LEFT_CURRENT = AUDIO_FLAG_VOLUME | AUDIO_FLAG_LEFT,
        RIGHT_CURRENT = AUDIO_FLAG_VOLUME,
        LEFT_RAMP = AUDIO_FLAG_LEFT,
        RIGHT_RAMP = 0,
        EFFECT_MIX = AUDIO_FLAG_AUXILIARY,
    };
    const struct { uint32_t flags; int32_t target, rate, fraction; } commands[] = {
        {LEFT_CURRENT, MIXER_LEFT, -1, -1},
        {RIGHT_CURRENT, MIXER_RIGHT, -1, -1},
        {LEFT_RAMP, MIXER_LEFT_TARGET, MIXER_LEFT_RATE, MIXER_LEFT_FRACTION},
        {RIGHT_RAMP, MIXER_RIGHT_TARGET, MIXER_RIGHT_RATE, MIXER_RIGHT_FRACTION},
        {EFFECT_MIX, MIXER_DRY, -1, MIXER_WET},
    };
    for (unsigned i = 0; i < sizeof(commands) / sizeof(commands[0]); ++i) {
        const uint32_t rate = commands[i].rate < 0 ? 0 : MEM_HU(commands[i].rate, filter);
        const uint32_t fraction = commands[i].fraction < 0 ? 0 : MEM_HU(commands[i].fraction, filter);
        list =
            aero_audio_set_volume(rdram, list, commands[i].flags, MEM_HU(commands[i].target, filter), rate, fraction);
    }
    return list;
}

static gpr mix_part(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr input, gpr output, int32_t samples,
                    gpr offset, gpr list) {
    enum { ENVELOPE_CONTINUE = AUDIO_FLAG_AUXILIARY, ENVELOPE_RESTART = AUDIO_FLAG_AUXILIARY | AUDIO_FLAG_START };
    if (MEM_W(MIXER_MOTION, filter) != 1 || samples == 0) return list;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    list = aero_filter_render(rdram, ctx, MEM_W(FILTER_SOURCE, filter), input, samples, offset, list);
    const uint32_t bytes = (uint32_t)samples * SAMPLE_BYTES;
    const uint32_t target = (uint32_t)POINTEE_H(output);
    list = aero_audio_set_buffer(rdram, list, (uint32_t)POINTEE_H(input), target + BUFFER_LEFT, bytes);
    list = aero_audio_set_other_buffers(rdram, list, target + BUFFER_RIGHT, target + BUFFER_AUXILIARY_LEFT,
                                        target + BUFFER_AUXILIARY_RIGHT);
    uint32_t flags = ENVELOPE_CONTINUE;
    if (MEM_W(MIXER_FIRST, filter) != 0) {
        MEM_W(MIXER_FIRST, filter) = 0;
        start_ramp(rdram, filter);
        list = ramp_commands(rdram, filter, list);
        flags = ENVELOPE_RESTART;
    }
    list = aero_audio_memory_command(rdram, ctx, list, AUDIO_MIX_ENVELOPE, flags << 16, filter, MIXER_STATE);
    POINTEE_H(input) = (int16_t)((uint32_t)POINTEE_H(input) + bytes);
    MEM_W(MIXER_ELAPSED, filter) = (int32_t)((uint32_t)MEM_W(MIXER_ELAPSED, filter) + (uint32_t)samples);
    ctx->r29 = caller_stack;
    return list;
}

void aero_mix_envelope_part(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = mix_part(rdram, ctx, ctx->r19, ctx->r22, ctx->r16, (int32_t)ctx->r21, ctx->r7, ctx->r8);
}

static void settle_ramp(uint8_t* rdram, gpr filter) {
    const int32_t duration = MEM_W(MIXER_DURATION, filter);
    const int32_t elapsed = MEM_W(MIXER_ELAPSED, filter);
    if (elapsed >= duration) {
        const int16_t left = left_volume(rdram, filter);
        const int16_t right = right_volume(rdram, filter);
        MEM_H(MIXER_LEFT_TARGET, filter) = left;
        MEM_W(MIXER_ELAPSED, filter) = duration;
        MEM_H(MIXER_LEFT, filter) = left;
        MEM_H(MIXER_RIGHT_TARGET, filter) = right;
        MEM_H(MIXER_RIGHT, filter) = right;
    } else {
        MEM_H(MIXER_LEFT, filter) =
            (int16_t)TRUNC_W_S(volume_after((float)MEM_H(MIXER_LEFT, filter), elapsed,
                                            MEM_H(MIXER_LEFT_RATE, filter), MEM_HU(MIXER_LEFT_FRACTION, filter)));
        MEM_H(MIXER_RIGHT, filter) = (int16_t)TRUNC_W_S(volume_after((float)MEM_H(MIXER_RIGHT, filter), elapsed,
                                                                        MEM_H(MIXER_RIGHT_RATE, filter),
                                                                        MEM_HU(MIXER_RIGHT_FRACTION, filter)));
    }
    if (MEM_H(MIXER_LEFT, filter) == 0) MEM_H(MIXER_LEFT, filter) = 1;
    if (MEM_H(MIXER_RIGHT, filter) == 0) MEM_H(MIXER_RIGHT, filter) = 1;
}

static int16_t squared_volume(int32_t volume) {
    return (int16_t)((int32_t)((uint32_t)volume * (uint32_t)volume) >> 15);
}

static void start_wave(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr update, int32_t wave_field) {
    if (MEM_H(START_PARAMETER_UNITY_PITCH, update) != 0) aero_filter_set(rdram, ctx, filter, FILTER_SET_UNITY_PITCH, 0);
    aero_filter_set(rdram, ctx, filter, FILTER_SET_WAVE_TABLE, MEM_W(wave_field, update));
    aero_filter_set(rdram, ctx, filter, FILTER_START, 0);
}

static void start_voice(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr update) {
    start_wave(rdram, ctx, filter, update, START_PARAMETER_WAVE_TABLE);
    MEM_W(MIXER_FIRST, filter) = 1;
    MEM_W(MIXER_ELAPSED, filter) = 0;
    MEM_W(MIXER_DURATION, filter) = MEM_W(START_PARAMETER_ATTACK_SAMPLES, update);
    MEM_H(MIXER_VOLUME, filter) = squared_volume(MEM_H(START_PARAMETER_VOLUME, update));
    MEM_H(MIXER_PAN, filter) = MEM_BU(START_PARAMETER_PAN, update);
    set_effect_mix(rdram, filter, MEM_BU(START_PARAMETER_EFFECT_MIX, update));
    const int ramps = MEM_W(START_PARAMETER_ATTACK_SAMPLES, update) != 0;
    MEM_H(MIXER_LEFT, filter) = ramps ? 1 : left_volume(rdram, filter);
    MEM_H(MIXER_RIGHT, filter) = ramps ? 1 : right_volume(rdram, filter);
    const gpr source = MEM_W(FILTER_SOURCE, filter);
    if (source != 0) aero_filter_set(rdram, ctx, source, FILTER_SET_PITCH, MEM_W(PARAMETER_DATA, update));
}

static void change_ramp(uint8_t* rdram, gpr filter, gpr update) {
    const int32_t value = MEM_W(PARAMETER_DATA, update);
    settle_ramp(rdram, filter);
    switch (MEM_H(PARAMETER_TYPE, update)) {
        case FILTER_SET_PAN: MEM_H(MIXER_PAN, filter) = (int16_t)value; break;
        case FILTER_SET_VOLUME:
            MEM_W(MIXER_ELAPSED, filter) = 0;
            MEM_H(MIXER_VOLUME, filter) = squared_volume(value);
            MEM_W(MIXER_DURATION, filter) = MEM_W(PARAMETER_RAMP_SAMPLES, update);
            break;
        case FILTER_SET_EFFECT_MIX: set_effect_mix(rdram, filter, value); break;
        default: break;
    }
    MEM_W(MIXER_FIRST, filter) = 1;
}

void aero_render_envelope_mixer(uint8_t* rdram, recomp_context* ctx) {
    enum { OUTPUT = 0x8E, INPUT = 0x9E };
    const uint32_t retire_voice = AERO_ENTRY(aero_retire_voice);
    const uint32_t free_update = AERO_ENTRY(aero_free_synth_update);
    const gpr filter = ctx->r4;
    int32_t samples = (int32_t)ctx->r6;
    const gpr offset = ctx->r7;
    gpr list = MEM_W(RENDER_COMMANDS, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0xA8);
    const gpr input = ADD32(ctx->r29, INPUT);
    const gpr output = ADD32(ctx->r29, OUTPUT);
    POINTEE_H(output) = 0;
    POINTEE_H(input) = 0;
    uint32_t now = (uint32_t)offset;
    gpr update;
    while ((update = MEM_W(MIXER_UPDATE_HEAD, filter)) != 0) {
        const uint32_t time = (uint32_t)MEM_W(PARAMETER_TIME, update);
        const int32_t part = (int32_t)(time - now);
        if (part > samples) break;
        now = time;
        const int16_t type = MEM_H(PARAMETER_TYPE, update);
        switch (type) {
            case FILTER_FREE_VOICE:
                MEM_W(PVOICE_OFFSET, MEM_W(PARAMETER_DATA, update)) = 0;
                aero_guest_call(rdram, ctx, retire_voice, GLOBAL_W(SYNTHESIZER), MEM_W(PARAMETER_DATA, update), 0, 0);
                break;
            case FILTER_START_VOICE_WITH_PARAMETERS: start_voice(rdram, ctx, filter, update); break;
            case FILTER_START_VOICE: start_wave(rdram, ctx, filter, update, PARAMETER_DATA); break;
            case FILTER_SET_VOLUME:
            case FILTER_SET_PAN:
            case FILTER_SET_EFFECT_MIX:
                list = mix_part(rdram, ctx, filter, input, output, part, offset, list);
                change_ramp(rdram, filter, MEM_W(MIXER_UPDATE_HEAD, filter));
                break;
            case FILTER_STOP_VOICE:
                list = mix_part(rdram, ctx, filter, input, output, part, offset, list);
                aero_filter_set(rdram, ctx, filter, FILTER_RESET, 0);
                break;
            default: {
                list = mix_part(rdram, ctx, filter, input, output, part, offset, list);
                const gpr current = MEM_W(MIXER_UPDATE_HEAD, filter);
                aero_filter_set(rdram, ctx, filter, MEM_H(PARAMETER_TYPE, current), MEM_W(PARAMETER_DATA, current));
                break;
            }
        }
        POINTEE_H(output) = (int16_t)((uint32_t)POINTEE_H(output) + (uint32_t)part * SAMPLE_BYTES);
        samples = (int32_t)((uint32_t)samples - (uint32_t)part);
        const gpr finished = MEM_W(MIXER_UPDATE_HEAD, filter);
        const gpr next = MEM_W(PARAMETER_NEXT, finished);
        MEM_W(MIXER_UPDATE_HEAD, filter) = (int32_t)next;
        if (next == 0) MEM_W(MIXER_UPDATE_TAIL, filter) = 0;
        aero_guest_call(rdram, ctx, free_update, finished, 0, 0, 0);
    }
    list = mix_part(rdram, ctx, filter, input, output, samples, offset, list);
    const int32_t duration = MEM_W(MIXER_DURATION, filter);
    if (MEM_W(MIXER_ELAPSED, filter) > duration) MEM_W(MIXER_ELAPSED, filter) = duration;
    ctx->r2 = list;
    ctx->r29 = caller_stack;
}

static void init_filter(uint8_t* rdram, gpr filter, gpr render, gpr set, int32_t type) {
    MEM_W(FILTER_SOURCE, filter) = 0;
    MEM_W(FILTER_HANDLER, filter) = (int32_t)render;
    MEM_W(FILTER_SET_PARAMETER, filter) = (int32_t)set;
    MEM_H(FILTER_INPUT, filter) = 0;
    MEM_H(FILTER_OUTPUT, filter) = 0;
    MEM_W(FILTER_TYPE, filter) = type;
}

void aero_init_filter(uint8_t* rdram, recomp_context* ctx) {
    init_filter(rdram, ctx->r4, ctx->r5, ctx->r6, (int32_t)ctx->r7);
}

void aero_init_save_filter(uint8_t* rdram, recomp_context* ctx) {
    const gpr filter = ctx->r4;
    init_filter(rdram, filter, AERO_ENTRY(aero_render_save_filter), AERO_ENTRY(aero_set_save_filter), FILTER_TYPE_SAVE);
    MEM_W(SAVE_OUTPUT, filter) = 0;
    MEM_W(SAVE_FIRST, filter) = 1;
}

static void init_bus(uint8_t* rdram, gpr bus, gpr sources, int32_t limit) {
    MEM_W(MAIN_BUS_SOURCE_COUNT, bus) = 0;
    MEM_W(MAIN_BUS_MAXIMUM_SOURCES, bus) = limit;
    MEM_W(MAIN_BUS_SOURCES, bus) = (int32_t)sources;
}

void aero_init_main_bus(uint8_t* rdram, recomp_context* ctx) {
    init_filter(rdram, ctx->r4, AERO_ENTRY(aero_render_main_bus), AERO_ENTRY(aero_set_main_bus), FILTER_TYPE_MAIN_BUS);
    init_bus(rdram, ctx->r4, ctx->r5, (int32_t)ctx->r6);
}

void aero_init_auxiliary_bus(uint8_t* rdram, recomp_context* ctx) {
    init_filter(rdram, ctx->r4, AERO_ENTRY(aero_render_auxiliary_bus), AERO_ENTRY(aero_set_auxiliary_bus),
                FILTER_TYPE_AUXILIARY_BUS);
    init_bus(rdram, ctx->r4, ctx->r5, (int32_t)ctx->r6);
}

void aero_init_resampler(uint8_t* rdram, recomp_context* ctx) {
    const gpr filter = ctx->r4;
    const gpr heap = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    init_filter(rdram, filter, AERO_ENTRY(aero_render_resampler), AERO_ENTRY(aero_set_resampler), FILTER_TYPE_RESAMPLE);
    MEM_W(RESAMPLER_STATE, filter) = (int32_t)aero_audio_allocate(rdram, ctx, heap, 1, RESAMPLER_STATE_BYTES);
    MEM_W(RESAMPLER_FIRST, filter) = 1;
    MEM_W(RESAMPLER_MOTION, filter) = 0;
    MEM_W(RESAMPLER_UNITY_PITCH, filter) = 0;
    MEM_W(RESAMPLER_UPDATE_HEAD, filter) = 0;
    MEM_W(RESAMPLER_UPDATE_TAIL, filter) = 0;
    aero_guest_store_f32(rdram, filter, RESAMPLER_FRACTION, 0.0f);
    aero_guest_store_f32(rdram, filter, RESAMPLER_RATIO, 1.0f);
    ctx->r29 = caller_stack;
}

void aero_init_decoder(uint8_t* rdram, recomp_context* ctx) {
    const gpr filter = ctx->r4;
    const gpr create_dma = ctx->r5;
    const gpr heap = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    init_filter(rdram, filter, AERO_ENTRY(aero_render_decoder), AERO_ENTRY(aero_set_decoder), FILTER_TYPE_ADPCM);
    MEM_W(DECODER_STATE, filter) = (int32_t)aero_audio_allocate(rdram, ctx, heap, 1, DECODER_STATE_BYTES);
    MEM_W(DECODER_LOOP_STATE, filter) = (int32_t)aero_audio_allocate(rdram, ctx, heap, 1, DECODER_STATE_BYTES);
    MEM_W(DECODER_DMA, filter) =
        (int32_t)aero_guest_result(rdram, ctx, create_dma, ADD32(filter, DECODER_DMA_STATE), 0, 0, 0);
    MEM_W(DECODER_LAST_SAMPLE, filter) = 0;
    MEM_W(DECODER_FIRST, filter) = 1;
    MEM_W(DECODER_INPUT, filter) = 0;
    ctx->r29 = caller_stack;
}

void aero_init_envelope_mixer(uint8_t* rdram, recomp_context* ctx) {
    static const uint8_t cleared_words[] = {MIXER_MOTION, MIXER_ELAPSED, MIXER_DURATION,
                                            MIXER_UPDATE_HEAD, MIXER_UPDATE_TAIL, MIXER_SOURCES};
    static const uint8_t cleared_halves[] = {MIXER_DRY, MIXER_WET, MIXER_LEFT_FRACTION, MIXER_PAN};
    static const uint8_t unit_halves[] = {MIXER_VOLUME, MIXER_LEFT_TARGET, MIXER_RIGHT_TARGET,
                                          MIXER_LEFT, MIXER_RIGHT, MIXER_LEFT_RATE};
    const gpr filter = ctx->r4;
    const gpr heap = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    init_filter(rdram, filter, AERO_ENTRY(aero_render_envelope_mixer), AERO_ENTRY(aero_set_envelope_mixer),
                FILTER_TYPE_ENVELOPE_MIXER);
    MEM_W(MIXER_STATE, filter) = (int32_t)aero_audio_allocate(rdram, ctx, heap, 1, MIXER_STATE_BYTES);
    MEM_W(MIXER_FIRST, filter) = 1;
    for (unsigned i = 0; i < sizeof(cleared_words); ++i) MEM_W(cleared_words[i], filter) = 0;
    for (unsigned i = 0; i < sizeof(cleared_halves); ++i) MEM_H(cleared_halves[i], filter) = 0;
    for (unsigned i = 0; i < sizeof(unit_halves); ++i) MEM_H(unit_halves[i], filter) = 1;
    ctx->r29 = caller_stack;
}

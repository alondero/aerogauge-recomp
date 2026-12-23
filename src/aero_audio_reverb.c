#include "aero_audio_commands.h"

#define RENDER_REVERB  AERO_GUEST(0x8007A75Cu, 0x8007A07Cu)
#define SET_REVERB     AERO_GUEST(0x8007A744u, 0x8007A064u)
#define CHANGE_REVERB  AERO_GUEST(0x8007A4E8u, 0x80079E08u)
#define INIT_FILTER    AERO_ADDR(0x80079E30u, 0x80079750u)
#define SET_MAIN_BUS   AERO_ADDR(0x80071C20u, 0x80071F40u)

enum {
    SYNTH_MAIN_BUS = 0x30,
    SYNTH_AUXILIARY_BUS = 0x34,
    SYNTH_RATE = 0x44,
    AUXILIARY_BUS_SIZE = 0x4C,
    AUXILIARY_BUS_REVERB = 0x20,

    CONFIG_RATE = 0x18,
    CONFIG_EFFECT = 0x1C,
    CONFIG_PARAMETERS = 0x20,
    EFFECT_COUNT = 6,

    TYPE_REVERB = 5,
    REVERB_BASE = 0x14,
    REVERB_INPUT = 0x18,
    REVERB_LENGTH = 0x1C,
    REVERB_DELAYS = 0x20,
    REVERB_DELAY_COUNT = 0x24,
    REVERB_CHANGE = 0x28,

    DELAY_INPUT = 0x00,
    DELAY_OUTPUT = 0x04,
    DELAY_FORWARD_GAIN = 0x08,
    DELAY_BACKWARD_GAIN = 0x0A,
    DELAY_OUTPUT_GAIN = 0x0C,
    DELAY_CHORUS_STEP = 0x10,
    DELAY_CHORUS_PHASE = 0x14,
    DELAY_CHORUS_SAMPLES = 0x18,
    DELAY_CHORUS_DEPTH = 0x1C,
    DELAY_LOW_PASS = 0x20,
    DELAY_RESAMPLER = 0x24,
    DELAY_SIZE = 0x28,

    LOW_PASS_CUTOFF = 0x00,
    LOW_PASS_GAIN = 0x02,
    LOW_PASS_COEFFICIENTS = 0x08,
    LOW_PASS_COEFFICIENT_COUNT = 16,
    LOW_PASS_STATE = 0x28,
    LOW_PASS_FIRST = 0x2C,
    LOW_PASS_SIZE = 0x30,
    LOW_PASS_STATE_BYTES = 8,

    RESAMPLER_STATE = 0x14,
    RESAMPLER_FRACTION = 0x20,
    RESAMPLER_FIRST = 0x24,
    RESAMPLER_SIZE = 0x34,
    RESAMPLER_STATE_BYTES = 0x20,

    BUFFER_FIRST = 0x000,
    BUFFER_SECOND = 0x140,
    BUFFER_RESAMPLED = 0x280,
};

static const double chorus_depth_scale = 173123.404906676;

static void configure_low_pass(uint8_t* rdram, gpr filter) {
    enum { UNITY = 0x4000, HALF = LOW_PASS_COEFFICIENT_COUNT / 2 };
    const int16_t gain = (int16_t)(MEM_H(LOW_PASS_CUTOFF, filter) * UNITY >> 15);
    MEM_H(LOW_PASS_GAIN, filter) = (int16_t)(UNITY - gain);
    MEM_W(LOW_PASS_FIRST, filter) = 1;
    for (int i = 0; i < HALF; ++i) MEM_H(LOW_PASS_COEFFICIENTS + i * 2, filter) = 0;
    MEM_H(LOW_PASS_COEFFICIENTS + HALF * 2, filter) = gain;
    const double ratio = (double)gain / UNITY;
    double power = ratio;
    for (int i = HALF + 1; i < LOW_PASS_COEFFICIENT_COUNT; ++i) {
        power *= ratio;
        MEM_H(LOW_PASS_COEFFICIENTS + i * 2, filter) = (int16_t)TRUNC_W_D(power * UNITY);
    }
}

void aero_configure_low_pass(uint8_t* rdram, recomp_context* ctx) { configure_low_pass(rdram, ctx->r4); }

static gpr reverb_parameters(uint8_t* rdram, gpr config) {
    switch (MEM_BU(CONFIG_EFFECT, config)) {
        case 1: return AERO_GUEST(0x800948B0u, 0x800923F0u);
        case 2: return AERO_GUEST(0x80094918u, 0x80092458u);
        case 3: return AERO_GUEST(0x800949C8u, 0x80092508u);
        case 4: return AERO_GUEST(0x800949F0u, 0x80092530u);
        case 5: return AERO_GUEST(0x800949A0u, 0x800924E0u);
        case EFFECT_COUNT: return MEM_W(CONFIG_PARAMETERS, config);
        default: return AERO_GUEST(0x80094A18u, 0x80092558u);
    }
}

static float chorus_step(int32_t rate, int32_t output_rate) {
    return (float)((double)((float)rate / 1000.0f) * 2.0 / (double)output_rate);
}

static float chorus_depth(uint8_t* rdram, gpr delay, int32_t depth) {
    const uint32_t length = (uint32_t)MEM_W(DELAY_OUTPUT, delay) - (uint32_t)MEM_W(DELAY_INPUT, delay);
    return (float)((double)(float)depth / chorus_depth_scale * (double)length);
}

static void init_delay(uint8_t* rdram, recomp_context* ctx, gpr delay, gpr parameters, gpr config, gpr heap) {
    enum { INPUT, OUTPUT, BACKWARD_GAIN, FORWARD_GAIN, OUTPUT_GAIN, CHORUS_RATE, CHORUS_DEPTH, CUTOFF };
    MEM_W(DELAY_INPUT, delay) = MEM_W(INPUT * 4, parameters);
    MEM_W(DELAY_OUTPUT, delay) = MEM_W(OUTPUT * 4, parameters);
    MEM_H(DELAY_BACKWARD_GAIN, delay) = (int16_t)MEM_W(BACKWARD_GAIN * 4, parameters);
    MEM_H(DELAY_FORWARD_GAIN, delay) = (int16_t)MEM_W(FORWARD_GAIN * 4, parameters);
    MEM_H(DELAY_OUTPUT_GAIN, delay) = (int16_t)MEM_W(OUTPUT_GAIN * 4, parameters);
    const int32_t rate = MEM_W(CHORUS_RATE * 4, parameters);
    if (rate != 0) {
        aero_guest_store_f32(rdram, delay, DELAY_CHORUS_STEP, chorus_step(rate, MEM_W(CONFIG_RATE, config)));
        aero_guest_store_f32(rdram, delay, DELAY_CHORUS_PHASE, 1.0f);
        MEM_W(DELAY_CHORUS_SAMPLES, delay) = 0;
        aero_guest_store_f32(rdram, delay, DELAY_CHORUS_DEPTH,
                             chorus_depth(rdram, delay, MEM_W(CHORUS_DEPTH * 4, parameters)));
        MEM_W(DELAY_RESAMPLER, delay) = (int32_t)aero_audio_allocate(rdram, ctx, heap, 1, RESAMPLER_SIZE);
        const gpr state = aero_audio_allocate(rdram, ctx, heap, 1, RESAMPLER_STATE_BYTES);
        MEM_W(RESAMPLER_STATE, MEM_W(DELAY_RESAMPLER, delay)) = (int32_t)state;
        aero_guest_store_f32(rdram, MEM_W(DELAY_RESAMPLER, delay), RESAMPLER_FRACTION, 0.0f);
        MEM_W(RESAMPLER_FIRST, MEM_W(DELAY_RESAMPLER, delay)) = 1;
    } else {
        MEM_W(DELAY_RESAMPLER, delay) = 0;
    }
    if (MEM_W(CUTOFF * 4, parameters) != 0) {
        MEM_W(DELAY_LOW_PASS, delay) = (int32_t)aero_audio_allocate(rdram, ctx, heap, 1, LOW_PASS_SIZE);
        const gpr state = aero_audio_allocate(rdram, ctx, heap, 1, LOW_PASS_STATE_BYTES);
        MEM_W(LOW_PASS_STATE, MEM_W(DELAY_LOW_PASS, delay)) = (int32_t)state;
        MEM_H(LOW_PASS_CUTOFF, MEM_W(DELAY_LOW_PASS, delay)) = (int16_t)MEM_W(CUTOFF * 4, parameters);
        configure_low_pass(rdram, MEM_W(DELAY_LOW_PASS, delay));
    } else {
        MEM_W(DELAY_LOW_PASS, delay) = 0;
    }
}

static void init_reverb(uint8_t* rdram, recomp_context* ctx, gpr reverb, gpr config, gpr heap) {
    enum { FIRST_DELAY = 8, DELAY_PARAMETERS_SIZE = 0x20 };
    const gpr caller_stack = aero_guest_enter(ctx, 0x68);
    aero_guest_call(rdram, ctx, INIT_FILTER, reverb, 0, SET_REVERB, TYPE_REVERB);
    MEM_W(FILTER_RENDER, reverb) = (int32_t)RENDER_REVERB;
    MEM_W(REVERB_CHANGE, reverb) = (int32_t)CHANGE_REVERB;
    const gpr parameters = reverb_parameters(rdram, config);
    const uint8_t count = (uint8_t)MEM_W(0, parameters);
    MEM_B(REVERB_DELAY_COUNT, reverb) = (int8_t)count;
    MEM_W(REVERB_LENGTH, reverb) = MEM_W(4, parameters);
    MEM_W(REVERB_DELAYS, reverb) = (int32_t)aero_audio_allocate(rdram, ctx, heap, count, DELAY_SIZE);
    const gpr samples = aero_audio_allocate(rdram, ctx, heap, MEM_W(REVERB_LENGTH, reverb), 2);
    MEM_W(REVERB_BASE, reverb) = (int32_t)samples;
    MEM_W(REVERB_INPUT, reverb) = (int32_t)samples;
    for (uint16_t i = 0; i < (uint32_t)MEM_W(REVERB_LENGTH, reverb); ++i) MEM_H(i * 2, MEM_W(REVERB_BASE, reverb)) = 0;
    for (uint16_t i = 0; i < MEM_BU(REVERB_DELAY_COUNT, reverb); ++i) {
        const uint16_t first = (uint16_t)(FIRST_DELAY / 4 + i * (DELAY_PARAMETERS_SIZE / 4));
        init_delay(rdram, ctx, ADD32(MEM_W(REVERB_DELAYS, reverb), i * DELAY_SIZE), ADD32(parameters, first * 4), config, heap);
    }
    ctx->r29 = caller_stack;
}

void aero_init_reverb(uint8_t* rdram, recomp_context* ctx) { init_reverb(rdram, ctx, ctx->r4, ctx->r5, ctx->r6); }

void aero_create_reverb(uint8_t* rdram, recomp_context* ctx) {
    const gpr synth = ctx->r4;
    const int32_t offset = (int16_t)ctx->r5 * AUXILIARY_BUS_SIZE;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    init_reverb(rdram, ctx, ADD32(MEM_W(SYNTH_AUXILIARY_BUS, synth), offset + AUXILIARY_BUS_REVERB), ctx->r6, ctx->r7);
    const gpr bus = ADD32(MEM_W(SYNTH_AUXILIARY_BUS, synth), offset);
    MEM_W(AUXILIARY_BUS_REVERB + FILTER_SOURCE, bus) = (int32_t)bus;
    const gpr reverb = ADD32(MEM_W(SYNTH_AUXILIARY_BUS, synth), offset + AUXILIARY_BUS_REVERB);
    aero_guest_call(rdram, ctx, SET_MAIN_BUS, MEM_W(SYNTH_MAIN_BUS, synth), FILTER_ADD_SOURCE, reverb, 0);
    ctx->r2 = ADD32(MEM_W(SYNTH_AUXILIARY_BUS, synth), offset + AUXILIARY_BUS_REVERB);
    ctx->r29 = caller_stack;
}

void aero_set_reverb(uint8_t* rdram, recomp_context* ctx) {
    if ((int32_t)ctx->r5 == FILTER_SET_SOURCE) MEM_W(FILTER_SOURCE, ctx->r4) = (int32_t)ctx->r6;
    ctx->r2 = 0;
}

void aero_change_reverb(uint8_t* rdram, recomp_context* ctx) {
    enum {
        CHANGE_INPUT, CHANGE_OUTPUT, CHANGE_BACKWARD_GAIN, CHANGE_FORWARD_GAIN, CHANGE_OUTPUT_GAIN,
        CHANGE_CHORUS_RATE, CHANGE_CHORUS_DEPTH, CHANGE_CUTOFF, PARAMETERS_PER_DELAY, FIRST_PARAMETER = 2,
    };
    const int32_t parameter = (int32_t)((uint32_t)ctx->r5 - FIRST_PARAMETER);
    const int32_t value = MEM_W(0, ctx->r6);
    const gpr delay = ADD32(MEM_W(REVERB_DELAYS, ctx->r4), parameter / PARAMETERS_PER_DELAY * DELAY_SIZE);
    ctx->r2 = 0;
    switch (parameter & (PARAMETERS_PER_DELAY - 1)) {
        case CHANGE_INPUT: MEM_W(DELAY_INPUT, delay) = value & ~7; break;
        case CHANGE_OUTPUT: MEM_W(DELAY_OUTPUT, delay) = value & ~7; break;
        case CHANGE_BACKWARD_GAIN: MEM_H(DELAY_BACKWARD_GAIN, delay) = (int16_t)value; break;
        case CHANGE_FORWARD_GAIN: MEM_H(DELAY_FORWARD_GAIN, delay) = (int16_t)value; break;
        case CHANGE_OUTPUT_GAIN: MEM_H(DELAY_OUTPUT_GAIN, delay) = (int16_t)value; break;
        case CHANGE_CHORUS_RATE:
            aero_guest_store_f32(rdram, delay, DELAY_CHORUS_STEP,
                                 chorus_step(value, MEM_W(SYNTH_RATE, MEM_W(0, SYNTHESIZER))));
            break;
        case CHANGE_CHORUS_DEPTH:
            aero_guest_store_f32(rdram, delay, DELAY_CHORUS_DEPTH, chorus_depth(rdram, delay, value));
            break;
        case CHANGE_CUTOFF: {
            const gpr filter = MEM_W(DELAY_LOW_PASS, delay);
            if (filter == 0) break;
            MEM_H(LOW_PASS_CUTOFF, filter) = (int16_t)value;
            configure_low_pass(rdram, MEM_W(DELAY_LOW_PASS, delay));
            break;
        }
        default: break;
    }
}

static float modulate_delay(uint8_t* rdram, gpr delay, int32_t samples) {
    float phase = aero_guest_load_f32(rdram, delay, DELAY_CHORUS_PHASE) +
                  aero_guest_load_f32(rdram, delay, DELAY_CHORUS_STEP) * (float)samples;
    if ((double)phase > 2.0) phase = (float)((double)phase - 4.0);
    aero_guest_store_f32(rdram, delay, DELAY_CHORUS_PHASE, phase);
    if (phase < 0.0f) phase = -phase;
    return aero_guest_load_f32(rdram, delay, DELAY_CHORUS_DEPTH) * (float)((double)phase - 1.0);
}

void aero_modulate_delay(uint8_t* rdram, recomp_context* ctx) {
    ctx->f0.fl = modulate_delay(rdram, ctx->r4, (int32_t)ctx->r5);
}

static gpr filter_low_pass(uint8_t* rdram, recomp_context* ctx, gpr filter, uint32_t buffer, int32_t samples, gpr list) {
    list = aero_audio_buffer(rdram, list, buffer, buffer, (uint32_t)samples * 2);
    list = aero_audio_address_command(rdram, ctx, list, AUDIO_LOAD_CODEBOOK, LOW_PASS_COEFFICIENT_COUNT * 2,
                                      ADD32(filter, LOW_PASS_COEFFICIENTS));
    const uint32_t flags = (uint32_t)MEM_W(LOW_PASS_FIRST, filter) & 0xFF;
    const uint32_t gain = MEM_HU(LOW_PASS_GAIN, filter);
    list = aero_audio_memory_command(rdram, ctx, list, AUDIO_FILTER, aero_halves(flags, gain), filter, LOW_PASS_STATE);
    MEM_W(LOW_PASS_FIRST, filter) = 0;
    return list;
}

void aero_filter_low_pass(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    ctx->r2 = filter_low_pass(rdram, ctx, ctx->r4, (uint32_t)ctx->r5, (int32_t)ctx->r6, ctx->r7);
    ctx->r29 = caller_stack;
}

typedef struct {
    uint32_t start, first_bytes, second_bytes;
} RingSpan;

static RingSpan ring_span(uint8_t* rdram, gpr reverb, gpr address, int32_t samples) {
    const uint32_t length = (uint32_t)MEM_W(REVERB_LENGTH, reverb) * 2;
    const uint32_t base = (uint32_t)MEM_W(REVERB_BASE, reverb);
    const uint32_t ring_end = base + length;
    uint32_t start = (uint32_t)address;
    if (start < base) start += length;
    const uint32_t bytes = (uint32_t)samples * 2;
    const uint32_t end = start + bytes;
    if (end <= ring_end) return (RingSpan){start, bytes, 0};
    return (RingSpan){start, (ring_end - start) & ~1u, (end - ring_end) & ~1u};
}

static int wraps_ring(uint8_t* rdram, gpr reverb, const RingSpan* span, int32_t samples) {
    const uint32_t ring_end = (uint32_t)MEM_W(REVERB_BASE, reverb) + (uint32_t)MEM_W(REVERB_LENGTH, reverb) * 2;
    return ring_end < span->start + (uint32_t)samples * 2;
}

static gpr save_ring(uint8_t* rdram, recomp_context* ctx, gpr reverb, gpr address, uint32_t buffer, int32_t samples,
                     gpr list) {
    const RingSpan span = ring_span(rdram, reverb, address, samples);
    const int wraps = wraps_ring(rdram, reverb, &span, samples);
    list = aero_audio_buffer(rdram, list, 0, buffer, span.first_bytes);
    list = aero_audio_address_command(rdram, ctx, list, AUDIO_SAVE, 0, (gpr)(int32_t)span.start);
    if (!wraps) return list;
    list = aero_audio_buffer(rdram, list, 0, buffer + span.first_bytes, span.second_bytes);
    list = aero_audio_memory_command(rdram, ctx, list, AUDIO_SAVE, 0, reverb, REVERB_BASE);
    return aero_audio_buffer(rdram, list, 0, 0, (uint32_t)samples * 2);
}

static gpr load_ring(uint8_t* rdram, recomp_context* ctx, gpr reverb, gpr address, uint32_t buffer, int32_t samples,
                     gpr list) {
    const RingSpan span = ring_span(rdram, reverb, address, samples);
    const int wraps = wraps_ring(rdram, reverb, &span, samples);
    list = aero_audio_buffer(rdram, list, buffer, 0, span.first_bytes);
    list = aero_audio_address_command(rdram, ctx, list, AUDIO_LOAD, 0, (gpr)(int32_t)span.start);
    if (wraps) {
        list = aero_audio_buffer(rdram, list, buffer + span.first_bytes, 0, span.second_bytes);
        list = aero_audio_memory_command(rdram, ctx, list, AUDIO_LOAD, 0, reverb, REVERB_BASE);
    }
    return aero_audio_buffer(rdram, list, 0, 0, (uint32_t)samples * 2);
}

void aero_save_reverb_samples(uint8_t* rdram, recomp_context* ctx) {
    const gpr list = MEM_W(RENDER_COMMANDS, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0x60);
    ctx->r2 = save_ring(rdram, ctx, ctx->r4, ctx->r5, (uint32_t)ctx->r6, (int32_t)ctx->r7, list);
    ctx->r29 = caller_stack;
}

void aero_load_reverb_samples(uint8_t* rdram, recomp_context* ctx) {
    const gpr list = MEM_W(RENDER_COMMANDS, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0x60);
    ctx->r2 = load_ring(rdram, ctx, ctx->r4, ctx->r5, (uint32_t)ctx->r6, (int32_t)ctx->r7, list);
    ctx->r29 = caller_stack;
}

static gpr load_delay_output(uint8_t* rdram, recomp_context* ctx, gpr reverb, gpr delay, uint32_t buffer,
                             int32_t samples, gpr list) {
    if (MEM_W(DELAY_RESAMPLER, delay) == 0) {
        const uint32_t output = (uint32_t)MEM_W(DELAY_OUTPUT, delay);
        return load_ring(rdram, ctx, reverb, SUB32(MEM_W(REVERB_INPUT, reverb), output * 2), buffer, samples, list);
    }
    const int32_t length = (int32_t)((uint32_t)MEM_W(DELAY_OUTPUT, delay) - (uint32_t)MEM_W(DELAY_INPUT, delay));
    const float shift = modulate_delay(rdram, delay, samples) / (float)length;
    const float rounded = (float)TRUNC_W_S(shift * 32768.0f) / 32768.0f;
    const float ratio = (float)(1.0 - (double)rounded);
    const gpr resampler = MEM_W(DELAY_RESAMPLER, delay);
    const float wanted = aero_guest_load_f32(rdram, resampler, RESAMPLER_FRACTION) + ratio * (float)samples;
    const int32_t input_samples = TRUNC_W_S(wanted);
    aero_guest_store_f32(rdram, resampler, RESAMPLER_FRACTION, wanted - (float)input_samples);

    const uint32_t distance = (uint32_t)MEM_W(DELAY_OUTPUT, delay) - (uint32_t)MEM_W(DELAY_CHORUS_SAMPLES, delay);
    const gpr address = SUB32(MEM_W(REVERB_INPUT, reverb), distance * 2);
    const uint32_t skipped = ((uint32_t)address & 7) >> 1;
    list = load_ring(rdram, ctx, reverb, SUB32(address, skipped * 2), BUFFER_RESAMPLED,
                     (int32_t)((uint32_t)input_samples + skipped), list);
    list = aero_audio_buffer(rdram, list, BUFFER_RESAMPLED + skipped * 2, buffer, (uint32_t)samples * 2);
    const uint32_t flags = (uint32_t)MEM_W(RESAMPLER_FIRST, MEM_W(DELAY_RESAMPLER, delay)) & 0xFF;
    const uint32_t step = (uint32_t)TRUNC_W_S(ratio * 32768.0f);
    list = aero_audio_memory_command(rdram, ctx, list, AUDIO_RESAMPLE, aero_halves(flags, step),
                                     MEM_W(DELAY_RESAMPLER, delay), RESAMPLER_STATE);
    MEM_W(RESAMPLER_FIRST, MEM_W(DELAY_RESAMPLER, delay)) = 0;
    MEM_W(DELAY_CHORUS_SAMPLES, delay) =
        (int32_t)((uint32_t)MEM_W(DELAY_CHORUS_SAMPLES, delay) + (uint32_t)input_samples - (uint32_t)samples);
    return list;
}

void aero_load_delay_output(uint8_t* rdram, recomp_context* ctx) {
    const gpr list = MEM_W(RENDER_COMMANDS, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0xC0);
    ctx->r2 = load_delay_output(rdram, ctx, ctx->r4, ctx->r5, (uint32_t)ctx->r6, (int32_t)ctx->r7, list);
    ctx->r29 = caller_stack;
}

static gpr delayed_address(uint8_t* rdram, gpr reverb, gpr delay, int32_t field) {
    return SUB32(MEM_W(REVERB_INPUT, reverb), (uint32_t)MEM_W(field, delay) * 2);
}

static gpr mix_buffers(uint8_t* rdram, gpr list, int16_t gain, uint32_t input, uint32_t output) {
    return aero_audio_command(rdram, list, AUDIO_MIX, (uint16_t)gain, aero_halves(input, output));
}

static gpr render_delay(uint8_t* rdram, recomp_context* ctx, gpr reverb, gpr delay, uint32_t input, uint32_t output,
                        int32_t samples, gpr read_from, gpr write_to, gpr list) {
    list = load_delay_output(rdram, ctx, reverb, delay, output, samples, list);
    const int16_t forward = MEM_H(DELAY_FORWARD_GAIN, delay);
    if (forward != 0) {
        list = mix_buffers(rdram, list, forward, input, output);
        if (MEM_W(DELAY_RESAMPLER, delay) == 0 && MEM_W(DELAY_LOW_PASS, delay) == 0) {
            list = save_ring(rdram, ctx, reverb, write_to, output, samples, list);
        }
    }
    const int16_t backward = MEM_H(DELAY_BACKWARD_GAIN, delay);
    if (backward != 0) {
        list = mix_buffers(rdram, list, backward, output, input);
        list = save_ring(rdram, ctx, reverb, read_from, input, samples, list);
    }
    const gpr low_pass = MEM_W(DELAY_LOW_PASS, delay);
    if (low_pass != 0) list = filter_low_pass(rdram, ctx, low_pass, output, samples, list);
    if (MEM_W(DELAY_RESAMPLER, delay) == 0) list = save_ring(rdram, ctx, reverb, write_to, output, samples, list);
    const int16_t gain = MEM_H(DELAY_OUTPUT_GAIN, delay);
    if (gain != 0) list = mix_buffers(rdram, list, gain, output, BUFFER_AUXILIARY_RIGHT);
    return list;
}

void aero_render_reverb(uint8_t* rdram, recomp_context* ctx) {
    enum { LEFT_GAIN = 0xDA83, RIGHT_GAIN = 0x5A82 };
    const gpr reverb = ctx->r4;
    const int32_t samples = (int32_t)ctx->r6;
    const uint32_t bytes = (uint32_t)samples * 2;
    gpr list = MEM_W(RENDER_COMMANDS, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0x148);
    list = aero_filter_render(rdram, ctx, MEM_W(FILTER_SOURCE, reverb), ctx->r5, samples, ctx->r7, list);
    list = aero_audio_buffer(rdram, list, 0, 0, bytes);
    list = mix_buffers(rdram, list, (int16_t)LEFT_GAIN, BUFFER_AUXILIARY_LEFT, BUFFER_AUXILIARY_LEFT);
    list = mix_buffers(rdram, list, RIGHT_GAIN, BUFFER_AUXILIARY_RIGHT, BUFFER_AUXILIARY_LEFT);
    list = save_ring(rdram, ctx, reverb, MEM_W(REVERB_INPUT, reverb), BUFFER_AUXILIARY_LEFT, samples, list);
    list = aero_audio_command(rdram, list, AUDIO_CLEAR, BUFFER_AUXILIARY_RIGHT, bytes);

    uint32_t input = BUFFER_FIRST;
    uint32_t output = BUFFER_SECOND;
    gpr previous_output = 0;
    for (int16_t i = 0; i < MEM_BU(REVERB_DELAY_COUNT, reverb); ++i) {
        const gpr delay = ADD32(MEM_W(REVERB_DELAYS, reverb), i * DELAY_SIZE);
        const gpr read_from = delayed_address(rdram, reverb, delay, DELAY_INPUT);
        const gpr write_to = delayed_address(rdram, reverb, delay, DELAY_OUTPUT);
        if (read_from == previous_output) {
            const uint32_t reused = output;
            output = input;
            input = reused;
        } else {
            list = load_ring(rdram, ctx, reverb, read_from, input, samples, list);
        }
        list = render_delay(rdram, ctx, reverb, delay, input, output, samples, read_from, write_to, list);
        previous_output = delayed_address(rdram, reverb, delay, DELAY_OUTPUT);
    }

    const uint32_t length = (uint32_t)MEM_W(REVERB_LENGTH, reverb) * 2;
    uint32_t next = (uint32_t)MEM_W(REVERB_INPUT, reverb) + bytes;
    if ((uint32_t)MEM_W(REVERB_BASE, reverb) + length < next) next -= length;
    MEM_W(REVERB_INPUT, reverb) = (int32_t)next;
    ctx->r2 = aero_audio_command(rdram, list, AUDIO_MOVE, BUFFER_AUXILIARY_RIGHT, aero_halves(BUFFER_AUXILIARY_LEFT, bytes));
    ctx->r29 = caller_stack;
}

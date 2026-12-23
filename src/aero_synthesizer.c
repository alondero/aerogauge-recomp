#include "aero_audio_list.h"
#include "aero_guest_sdk.h"

#define AUDIO_ALLOCATE        AERO_ADDR(0x80065B40u, 0x800665D0u)
#define CLOSE_SYNTHESIZER     AERO_ADDR(0x80071240u, 0x80071560u)
#define CONFIGURE_VOICES      AERO_ADDR(0x80071250u, 0x80071570u)
#define INIT_SAVE             AERO_ADDR(0x800713E0u, 0x80071700u)
#define INIT_AUXILIARY_BUS    AERO_ADDR(0x80071478u, 0x80071798u)
#define INIT_MAIN_BUS         AERO_ADDR(0x80071424u, 0x80071744u)
#define ALLOCATE_EFFECT       AERO_ADDR(0x80071B80u, 0x80071EA0u)
#define SET_MAIN_BUS          AERO_ADDR(0x80071C20u, 0x80071F40u)
#define INIT_DECODER          AERO_ADDR(0x80071554u, 0x80071874u)
#define SET_DECODER           AERO_ADDR(0x80071D70u, 0x80072090u)
#define INIT_RESAMPLER        AERO_ADDR(0x800714CCu, 0x800717ECu)
#define SET_RESAMPLER         AERO_ADDR(0x800728C0u, 0x80072BE0u)
#define INIT_ENVELOPE_MIXER   AERO_ADDR(0x800715FCu, 0x8007191Cu)
#define SET_ENVELOPE_MIXER    AERO_ADDR(0x80072CD4u, 0x80072FF4u)
#define SET_AUXILIARY_BUS     AERO_ADDR(0x80073820u, 0x80073B40u)
#define SET_SAVE              AERO_ADDR(0x80073930u, 0x80073C50u)
#define SYNTHESIZER           AERO_GUEST(0x80092E40u, 0x80090D90u)

enum {
    SYNTH_PLAYERS = 0x00,
    SYNTH_FREE_VOICES = 0x04,
    SYNTH_USED_VOICES = 0x0C,
    SYNTH_PENDING_VOICES = 0x14,
    SYNTH_UPDATE_SAMPLES = 0x1C,
    SYNTH_SAMPLES = 0x20,
    SYNTH_DMA = 0x24,
    SYNTH_HEAP = 0x28,
    SYNTH_FREE_UPDATES = 0x2C,
    SYNTH_MAIN_BUS = 0x30,
    SYNTH_AUXILIARY_BUS = 0x34,
    SYNTH_OUTPUT = 0x38,
    SYNTH_VOICE_COUNT = 0x3C,
    SYNTH_AUXILIARY_COUNT = 0x40,
    SYNTH_RATE = 0x44,
    SYNTH_BLOCK_SAMPLES = 0x48,

    CONFIG_VOICES = 0x04,
    CONFIG_UPDATES = 0x08,
    CONFIG_DMA = 0x10,
    CONFIG_HEAP = 0x14,
    CONFIG_RATE = 0x18,
    CONFIG_EFFECT = 0x1C,

    PLAYER_HANDLER = 0x08,
    PLAYER_CALL_TIME = 0x10,

    FILTER_RENDER = 0x04,
    FILTER_SET = 0x08,
    FILTER_ADD_SOURCE = 2,
    FILTER_SET_SOURCE = 1,
    FILTER_SET_OUTPUT = 6,

    SAVE_SIZE = 0x1C,
    MAIN_BUS_SIZE = 0x20,
    AUXILIARY_BUS_SIZE = 0x4C,
    VOICE_SIZE = 0xDC,
    UPDATE_SIZE = 0x1C,
    VOICE_LAST_FILTER = 0x0C,
    VOICE_DECODER = 0x10,
    VOICE_RESAMPLER = 0x58,
    VOICE_ENVELOPE = 0x8C,

    BLOCK_SAMPLES = 160,
    SAMPLE_ALIGNMENT = 16,
};

void aero_unlink_audio_node(uint8_t* rdram, recomp_context* ctx) { aero_list_unlink(rdram, ctx->r4); }
void aero_insert_audio_node(uint8_t* rdram, recomp_context* ctx) { aero_list_insert_after(rdram, ctx->r4, ctx->r5); }

void aero_stop_synthesizer(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_W(0, SYNTHESIZER) == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    LOOKUP_FUNC(CLOSE_SYNTHESIZER)(rdram, ctx);
    MEM_W(0, SYNTHESIZER) = 0;
    ctx->r29 = caller_stack;
}

static void create_synthesizer(uint8_t* rdram, recomp_context* ctx, gpr synth, gpr config);

void aero_start_synthesizer(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_W(0, SYNTHESIZER) != 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    MEM_W(0, SYNTHESIZER) = (int32_t)ctx->r4;
    create_synthesizer(rdram, ctx, ctx->r4, ctx->r5);
    ctx->r29 = caller_stack;
}

void aero_configure_player_voices(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_guest_call(rdram, ctx, CONFIGURE_VOICES, MEM_W(0x14, ctx->r4), ctx->r4, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_configure_voices(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_guest_call(rdram, ctx, CONFIGURE_VOICES, MEM_W(0, SYNTHESIZER), ctx->r4, 0, 0);
    ctx->r29 = caller_stack;
}

static int32_t samples_for(uint8_t* rdram, gpr synth, int32_t microseconds) {
    const float scaled = (float)microseconds * (float)MEM_W(SYNTH_RATE, synth);
    return TRUNC_W_S((float)((double)scaled / 1000000.0 + 0.5));
}

void aero_microseconds_to_samples(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = (gpr)(int32_t)(samples_for(rdram, ctx->r4, (int32_t)ctx->r5) & -SAMPLE_ALIGNMENT);
}

void aero_retire_voice(uint8_t* rdram, recomp_context* ctx) {
    aero_list_unlink(rdram, ctx->r5);
    aero_list_insert_after(rdram, ctx->r5, ADD32(ctx->r4, SYNTH_PENDING_VOICES));
}

static void free_retired_voices(uint8_t* rdram, gpr synth) {
    gpr voice;
    while ((voice = MEM_W(SYNTH_PENDING_VOICES, synth)) != 0) {
        aero_list_unlink(rdram, voice);
        aero_list_insert_after(rdram, voice, ADD32(synth, SYNTH_FREE_VOICES));
    }
}

void aero_free_retired_voices(uint8_t* rdram, recomp_context* ctx) { free_retired_voices(rdram, ctx->r4); }

void aero_free_synth_update(uint8_t* rdram, recomp_context* ctx) {
    const gpr synth = MEM_W(0, SYNTHESIZER);
    MEM_W(0, ctx->r4) = MEM_W(SYNTH_FREE_UPDATES, synth);
    MEM_W(SYNTH_FREE_UPDATES, synth) = (int32_t)ctx->r4;
}

void aero_allocate_synth_update(uint8_t* rdram, recomp_context* ctx) {
    const gpr synth = MEM_W(0, SYNTHESIZER);
    const gpr update = MEM_W(SYNTH_FREE_UPDATES, synth);
    if (update != 0) {
        MEM_W(SYNTH_FREE_UPDATES, synth) = MEM_W(0, update);
        MEM_W(0, update) = 0;
    }
    ctx->r2 = update;
}

static int32_t samples_until(uint8_t* rdram, gpr synth, gpr player) {
    return (int32_t)((uint32_t)MEM_W(PLAYER_CALL_TIME, player) - (uint32_t)MEM_W(SYNTH_SAMPLES, synth));
}

static gpr next_player(uint8_t* rdram, gpr synth) {
    gpr nearest = 0;
    int32_t wait = INT32_MAX;
    for (gpr player = MEM_W(SYNTH_PLAYERS, synth); player != 0; player = MEM_W(0, player)) {
        if (samples_until(rdram, synth, player) >= wait) continue;
        nearest = player;
        wait = samples_until(rdram, synth, player);
    }
    return nearest;
}

static void run_due_players(uint8_t* rdram, recomp_context* ctx, gpr synth, int32_t samples) {
    for (;;) {
        const gpr player = next_player(rdram, synth);
        MEM_W(SYNTH_UPDATE_SAMPLES, synth) = MEM_W(PLAYER_CALL_TIME, player);
        const int due = samples_until(rdram, synth, player) < samples;
        MEM_W(SYNTH_UPDATE_SAMPLES, synth) = MEM_W(SYNTH_UPDATE_SAMPLES, synth) & -SAMPLE_ALIGNMENT;
        if (!due) return;
        ctx->r4 = player;
        LOOKUP_FUNC(MEM_W(PLAYER_HANDLER, player))(rdram, ctx);
        const uint32_t elapsed = (uint32_t)samples_for(rdram, synth, (int32_t)ctx->r2);
        MEM_W(PLAYER_CALL_TIME, player) = (int32_t)((uint32_t)MEM_W(PLAYER_CALL_TIME, player) + elapsed);
    }
}

void aero_render_audio(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0xB8, OUTPUT_ADDRESS = 0xAA, COMMAND_SIZE = 8, COMMAND_SEGMENT = 0x07000000 };
    const gpr commands = ctx->r4;
    const gpr command_count = ctx->r5;
    gpr output = ctx->r6;
    int32_t samples = (int32_t)ctx->r7;
    const gpr synth = MEM_W(0, SYNTHESIZER);
    if (MEM_W(SYNTH_PLAYERS, synth) == 0) {
        MEM_W(0, command_count) = 0;
        ctx->r2 = commands;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr output_address = ADD32(ctx->r29, OUTPUT_ADDRESS);
    MEM_H(0, output_address) = 0;
    run_due_players(rdram, ctx, synth, samples);

    gpr command = commands;
    while (samples > 0) {
        const int32_t block = MEM_W(SYNTH_BLOCK_SAMPLES, synth) < samples ? MEM_W(SYNTH_BLOCK_SAMPLES, synth) : samples;
        const gpr next_command = aero_guest_write_command(rdram, command, COMMAND_SEGMENT, 0);
        const gpr filter = MEM_W(SYNTH_OUTPUT, synth);
        aero_guest_call(rdram, ctx, MEM_W(FILTER_SET, filter), filter, FILTER_SET_OUTPUT, output, 0);
        MEM_W(0x10, ctx->r29) = (int32_t)next_command;
        aero_guest_call(rdram, ctx, MEM_W(FILTER_RENDER, filter), filter, output_address, block, MEM_W(SYNTH_SAMPLES, synth));
        command = ctx->r2;
        samples -= block;
        output = ADD32(output, (uint32_t)block * 4);
        MEM_W(SYNTH_SAMPLES, synth) = (int32_t)((uint32_t)MEM_W(SYNTH_SAMPLES, synth) + (uint32_t)block);
    }
    MEM_W(0, command_count) = (int32_t)SUB32(command, commands) >> 3;
    free_retired_voices(rdram, synth);
    ctx->r2 = command;
    ctx->r29 = caller_stack;
}

static gpr allocate_records(uint8_t* rdram, recomp_context* ctx, gpr heap, int32_t count, int32_t size) {
    MEM_W(0x10, ctx->r29) = size;
    return aero_guest_result(rdram, ctx, AUDIO_ALLOCATE, 0, 0, heap, count);
}

static void create_buses(uint8_t* rdram, recomp_context* ctx, gpr synth, gpr config, gpr heap) {
    const gpr auxiliary = allocate_records(rdram, ctx, heap, 1, AUXILIARY_BUS_SIZE);
    MEM_W(SYNTH_AUXILIARY_BUS, synth) = (int32_t)auxiliary;
    MEM_W(SYNTH_AUXILIARY_COUNT, synth) = 1;
    const gpr auxiliary_sources = allocate_records(rdram, ctx, heap, MEM_W(CONFIG_VOICES, config), 4);
    aero_guest_call(rdram, ctx, INIT_AUXILIARY_BUS, MEM_W(SYNTH_AUXILIARY_BUS, synth), auxiliary_sources,
                    MEM_W(CONFIG_VOICES, config), 0);
    MEM_W(SYNTH_MAIN_BUS, synth) = (int32_t)allocate_records(rdram, ctx, heap, 1, MAIN_BUS_SIZE);
    const gpr main_sources = allocate_records(rdram, ctx, heap, MEM_W(CONFIG_VOICES, config), 4);
    aero_guest_call(rdram, ctx, INIT_MAIN_BUS, MEM_W(SYNTH_MAIN_BUS, synth), main_sources,
                    MEM_W(CONFIG_VOICES, config), 0);
    if (MEM_BU(CONFIG_EFFECT, config) != 0) {
        aero_guest_call(rdram, ctx, ALLOCATE_EFFECT, synth, 0, config, heap);
    } else {
        aero_guest_call(rdram, ctx, SET_MAIN_BUS, MEM_W(SYNTH_MAIN_BUS, synth), FILTER_ADD_SOURCE,
                        MEM_W(SYNTH_AUXILIARY_BUS, synth), 0);
    }
}

static void create_voice(uint8_t* rdram, recomp_context* ctx, gpr synth, gpr heap, gpr voice) {
    const gpr decoder = ADD32(voice, VOICE_DECODER);
    const gpr resampler = ADD32(voice, VOICE_RESAMPLER);
    const gpr envelope = ADD32(voice, VOICE_ENVELOPE);
    aero_list_insert_after(rdram, voice, ADD32(synth, SYNTH_FREE_VOICES));
    MEM_W(8, voice) = 0;
    aero_guest_call(rdram, ctx, INIT_DECODER, decoder, MEM_W(SYNTH_DMA, synth), heap, 0);
    aero_guest_call(rdram, ctx, SET_DECODER, decoder, FILTER_SET_SOURCE, 0, 0);
    aero_guest_call(rdram, ctx, INIT_RESAMPLER, resampler, heap, 0, 0);
    aero_guest_call(rdram, ctx, SET_RESAMPLER, resampler, FILTER_SET_SOURCE, decoder, 0);
    aero_guest_call(rdram, ctx, INIT_ENVELOPE_MIXER, envelope, heap, 0, 0);
    aero_guest_call(rdram, ctx, SET_ENVELOPE_MIXER, envelope, FILTER_SET_SOURCE, resampler, 0);
    aero_guest_call(rdram, ctx, SET_AUXILIARY_BUS, MEM_W(SYNTH_AUXILIARY_BUS, synth), FILTER_ADD_SOURCE, envelope, 0);
    MEM_W(VOICE_LAST_FILTER, voice) = (int32_t)envelope;
}

static void create_synthesizer(uint8_t* rdram, recomp_context* ctx, gpr synth, gpr config) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x78);
    const gpr heap = MEM_W(CONFIG_HEAP, config);
    MEM_W(SYNTH_PLAYERS, synth) = 0;
    MEM_W(SYNTH_VOICE_COUNT, synth) = MEM_W(CONFIG_VOICES, config);
    MEM_W(SYNTH_SAMPLES, synth) = 0;
    MEM_W(SYNTH_UPDATE_SAMPLES, synth) = 0;
    MEM_W(SYNTH_BLOCK_SAMPLES, synth) = BLOCK_SAMPLES;
    MEM_W(SYNTH_RATE, synth) = MEM_W(CONFIG_RATE, config);
    MEM_W(SYNTH_DMA, synth) = MEM_W(CONFIG_DMA, config);
    const gpr save = allocate_records(rdram, ctx, heap, 1, SAVE_SIZE);
    aero_guest_call(rdram, ctx, INIT_SAVE, save, 0, 0, 0);
    MEM_W(SYNTH_OUTPUT, synth) = (int32_t)save;
    create_buses(rdram, ctx, synth, config, heap);

    for (int32_t list = SYNTH_FREE_VOICES; list <= SYNTH_PENDING_VOICES; list += 8) {
        MEM_W(list + LIST_NEXT, synth) = 0;
        MEM_W(list + LIST_PREVIOUS, synth) = 0;
    }
    const gpr voices = allocate_records(rdram, ctx, heap, MEM_W(CONFIG_VOICES, config), VOICE_SIZE);
    for (int32_t i = 0; i < MEM_W(CONFIG_VOICES, config); ++i) {
        create_voice(rdram, ctx, synth, heap, ADD32(voices, i * VOICE_SIZE));
    }
    aero_guest_call(rdram, ctx, SET_SAVE, save, FILTER_SET_SOURCE, MEM_W(SYNTH_MAIN_BUS, synth), 0);

    const gpr updates = allocate_records(rdram, ctx, heap, MEM_W(CONFIG_UPDATES, config), UPDATE_SIZE);
    MEM_W(SYNTH_FREE_UPDATES, synth) = 0;
    for (int32_t i = 0; i < MEM_W(CONFIG_UPDATES, config); ++i) {
        const gpr update = ADD32(updates, i * UPDATE_SIZE);
        MEM_W(0, update) = MEM_W(SYNTH_FREE_UPDATES, synth);
        MEM_W(SYNTH_FREE_UPDATES, synth) = (int32_t)update;
    }
    MEM_W(SYNTH_HEAP, synth) = (int32_t)heap;
    ctx->r29 = caller_stack;
}

void aero_create_synthesizer(uint8_t* rdram, recomp_context* ctx) {
    create_synthesizer(rdram, ctx, ctx->r4, ctx->r5);
}

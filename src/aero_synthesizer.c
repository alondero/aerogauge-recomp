#include "aero_audio_commands.h"

enum {
    BLOCK_SAMPLES = 160,
    SAMPLE_ALIGNMENT = 16,
    VOICE_LIST_SIZE = 8,
};

void aero_unlink_audio_node(uint8_t* rdram, recomp_context* ctx) { aero_list_unlink(rdram, ctx->r4); }
void aero_insert_audio_node(uint8_t* rdram, recomp_context* ctx) { aero_list_insert_after(rdram, ctx->r4, ctx->r5); }

void aero_stop_synthesizer(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_W(SYNTHESIZER) == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    LOOKUP_FUNC(AERO_ENTRY(aero_close_synthesizer))(rdram, ctx);
    GLOBAL_W(SYNTHESIZER) = 0;
    ctx->r29 = caller_stack;
}

static void create_synthesizer(uint8_t* rdram, recomp_context* ctx, gpr synth, gpr config);

void aero_start_synthesizer(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_W(SYNTHESIZER) != 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    GLOBAL_W(SYNTHESIZER) = (int32_t)ctx->r4;
    create_synthesizer(rdram, ctx, ctx->r4, ctx->r5);
    ctx->r29 = caller_stack;
}

void aero_delete_sequence_player(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_remove_synth_player), MEM_W(SEQPLAYER_SYNTHESIZER, ctx->r4), ctx->r4, 0,
                    0);
    ctx->r29 = caller_stack;
}

void aero_delete_sound_player(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_remove_synth_player), GLOBAL_W(SYNTHESIZER), ctx->r4, 0, 0);
    ctx->r29 = caller_stack;
}

static int32_t samples_for(uint8_t* rdram, gpr synth, int32_t microseconds) {
    const float scaled = (float)microseconds * (float)MEM_W(SYNTH_OUTPUT_RATE, synth);
    return TRUNC_W_S((float)((double)scaled / (double)MICROSECONDS_PER_SECOND + 0.5));
}

void aero_microseconds_to_samples(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = (gpr)(int32_t)(samples_for(rdram, ctx->r4, (int32_t)ctx->r5) & -SAMPLE_ALIGNMENT);
}

void aero_retire_voice(uint8_t* rdram, recomp_context* ctx) {
    aero_list_unlink(rdram, ctx->r5);
    aero_list_insert_after(rdram, ctx->r5, ADD32(ctx->r4, SYNTH_LAME_VOICES));
}

static void free_retired_voices(uint8_t* rdram, gpr synth) {
    gpr voice;
    while ((voice = MEM_W(SYNTH_LAME_VOICES, synth)) != 0) {
        aero_list_unlink(rdram, voice);
        aero_list_insert_after(rdram, voice, ADD32(synth, SYNTH_FREE_VOICES));
    }
}

void aero_free_retired_voices(uint8_t* rdram, recomp_context* ctx) { free_retired_voices(rdram, ctx->r4); }

void aero_free_synth_update(uint8_t* rdram, recomp_context* ctx) {
    const gpr synth = GLOBAL_W(SYNTHESIZER);
    MEM_W(PARAMETER_NEXT, ctx->r4) = MEM_W(SYNTH_PARAMETER_LIST, synth);
    MEM_W(SYNTH_PARAMETER_LIST, synth) = (int32_t)ctx->r4;
}

void aero_allocate_synth_update(uint8_t* rdram, recomp_context* ctx) {
    const gpr synth = GLOBAL_W(SYNTHESIZER);
    const gpr update = MEM_W(SYNTH_PARAMETER_LIST, synth);
    if (update != 0) {
        MEM_W(SYNTH_PARAMETER_LIST, synth) = MEM_W(PARAMETER_NEXT, update);
        MEM_W(PARAMETER_NEXT, update) = 0;
    }
    ctx->r2 = update;
}

static int32_t samples_until(uint8_t* rdram, gpr synth, gpr player) {
    return (int32_t)((uint32_t)MEM_W(PLAYER_NEXT_CALL_SAMPLES, player) - (uint32_t)MEM_W(SYNTH_CURRENT_SAMPLES, synth));
}

static gpr next_player(uint8_t* rdram, gpr synth) {
    gpr nearest = 0;
    int32_t wait = INT32_MAX;
    for (gpr player = MEM_W(SYNTH_PLAYER_LIST, synth); player != 0; player = MEM_W(PLAYER_NEXT, player)) {
        if (samples_until(rdram, synth, player) >= wait) continue;
        nearest = player;
        wait = samples_until(rdram, synth, player);
    }
    return nearest;
}

static void run_due_players(uint8_t* rdram, recomp_context* ctx, gpr synth, int32_t samples) {
    for (;;) {
        const gpr player = next_player(rdram, synth);
        MEM_W(SYNTH_PARAMETER_SAMPLES, synth) = MEM_W(PLAYER_NEXT_CALL_SAMPLES, player);
        const int due = samples_until(rdram, synth, player) < samples;
        MEM_W(SYNTH_PARAMETER_SAMPLES, synth) = MEM_W(SYNTH_PARAMETER_SAMPLES, synth) & -SAMPLE_ALIGNMENT;
        if (!due) return;
        ctx->r4 = player;
        LOOKUP_FUNC(MEM_W(PLAYER_HANDLER, player))(rdram, ctx);
        const uint32_t elapsed = (uint32_t)samples_for(rdram, synth, (int32_t)ctx->r2);
        MEM_W(PLAYER_NEXT_CALL_SAMPLES, player) =
            (int32_t)((uint32_t)MEM_W(PLAYER_NEXT_CALL_SAMPLES, player) + elapsed);
    }
}

void aero_render_audio(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0xB8, OUTPUT_ADDRESS = 0xAA };
    const gpr commands = ctx->r4;
    const gpr command_count = ctx->r5;
    gpr output = ctx->r6;
    int32_t samples = (int32_t)ctx->r7;
    const gpr synth = GLOBAL_W(SYNTHESIZER);
    if (MEM_W(SYNTH_PLAYER_LIST, synth) == 0) {
        POINTEE_W(command_count) = 0;
        ctx->r2 = commands;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr output_address = ADD32(ctx->r29, OUTPUT_ADDRESS);
    POINTEE_H(output_address) = 0;
    run_due_players(rdram, ctx, synth, samples);

    gpr command = commands;
    while (samples > 0) {
        const int32_t block =
            MEM_W(SYNTH_MAXIMUM_OUTPUT_SAMPLES, synth) < samples ? MEM_W(SYNTH_MAXIMUM_OUTPUT_SAMPLES, synth) : samples;
        const gpr next_command = aero_audio_set_segment(rdram, command, 0, 0);
        const gpr filter = MEM_W(SYNTH_OUTPUT_FILTER, synth);
        aero_guest_call(rdram, ctx, MEM_W(FILTER_SET_PARAMETER, filter), filter, FILTER_SET_DRAM, output, 0);
        MEM_W(RENDER_COMMANDS, ctx->r29) = (int32_t)next_command;
        aero_guest_call(rdram, ctx, MEM_W(FILTER_HANDLER, filter), filter, output_address, block,
                        MEM_W(SYNTH_CURRENT_SAMPLES, synth));
        command = ctx->r2;
        samples -= block;
        output = ADD32(output, (uint32_t)block * STEREO_SAMPLE_BYTES);
        MEM_W(SYNTH_CURRENT_SAMPLES, synth) =
            (int32_t)((uint32_t)MEM_W(SYNTH_CURRENT_SAMPLES, synth) + (uint32_t)block);
    }
    POINTEE_W(command_count) = (int32_t)SUB32(command, commands) >> AUDIO_COMMAND_SIZE_SHIFT;
    free_retired_voices(rdram, synth);
    ctx->r2 = command;
    ctx->r29 = caller_stack;
}

static void create_buses(uint8_t* rdram, recomp_context* ctx, gpr synth, gpr config, gpr heap) {
    const gpr auxiliary = aero_audio_allocate(rdram, ctx, heap, 1, AUXILIARY_BUS_SIZE);
    MEM_W(SYNTH_AUXILIARY_BUS, synth) = (int32_t)auxiliary;
    MEM_W(SYNTH_AUXILIARY_BUS_COUNT, synth) = 1;
    const gpr auxiliary_sources =
        aero_audio_allocate(rdram, ctx, heap, MEM_W(SYNTH_CONFIG_PHYSICAL_VOICES, config), POINTER_BYTES);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_auxiliary_bus), MEM_W(SYNTH_AUXILIARY_BUS, synth),
                    auxiliary_sources, MEM_W(SYNTH_CONFIG_PHYSICAL_VOICES, config), 0);
    MEM_W(SYNTH_MAIN_BUS, synth) = (int32_t)aero_audio_allocate(rdram, ctx, heap, 1, MAIN_BUS_SIZE);
    const gpr main_sources =
        aero_audio_allocate(rdram, ctx, heap, MEM_W(SYNTH_CONFIG_PHYSICAL_VOICES, config), POINTER_BYTES);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_main_bus), MEM_W(SYNTH_MAIN_BUS, synth), main_sources,
                    MEM_W(SYNTH_CONFIG_PHYSICAL_VOICES, config), 0);
    if (MEM_BU(SYNTH_CONFIG_EFFECT_TYPE, config) != EFFECT_TYPE_NONE) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_create_reverb), synth, 0, config, heap);
    } else {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_main_bus), MEM_W(SYNTH_MAIN_BUS, synth), FILTER_ADD_SOURCE,
                        MEM_W(SYNTH_AUXILIARY_BUS, synth), 0);
    }
}

static void create_voice(uint8_t* rdram, recomp_context* ctx, gpr synth, gpr heap, gpr voice) {
    const gpr decoder = ADD32(voice, PVOICE_DECODER);
    const gpr resampler = ADD32(voice, PVOICE_RESAMPLER);
    const gpr envelope = ADD32(voice, PVOICE_ENVELOPE_MIXER);
    aero_list_insert_after(rdram, voice, ADD32(synth, SYNTH_FREE_VOICES));
    MEM_W(PVOICE_VIRTUAL_VOICE, voice) = 0;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_decoder), decoder, MEM_W(SYNTH_DMA_CREATOR, synth), heap, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_decoder), decoder, FILTER_SET_SOURCE, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_resampler), resampler, heap, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_resampler), resampler, FILTER_SET_SOURCE, decoder, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_envelope_mixer), envelope, heap, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_envelope_mixer), envelope, FILTER_SET_SOURCE, resampler, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_auxiliary_bus), MEM_W(SYNTH_AUXILIARY_BUS, synth),
                    FILTER_ADD_SOURCE, envelope, 0);
    MEM_W(PVOICE_CHANNEL_KNOB, voice) = (int32_t)envelope;
}

static void create_synthesizer(uint8_t* rdram, recomp_context* ctx, gpr synth, gpr config) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x78);
    const gpr heap = MEM_W(SYNTH_CONFIG_HEAP, config);
    MEM_W(SYNTH_PLAYER_LIST, synth) = 0;
    MEM_W(SYNTH_PHYSICAL_VOICE_COUNT, synth) = MEM_W(SYNTH_CONFIG_PHYSICAL_VOICES, config);
    MEM_W(SYNTH_CURRENT_SAMPLES, synth) = 0;
    MEM_W(SYNTH_PARAMETER_SAMPLES, synth) = 0;
    MEM_W(SYNTH_MAXIMUM_OUTPUT_SAMPLES, synth) = BLOCK_SAMPLES;
    MEM_W(SYNTH_OUTPUT_RATE, synth) = MEM_W(SYNTH_CONFIG_OUTPUT_RATE, config);
    MEM_W(SYNTH_DMA_CREATOR, synth) = MEM_W(SYNTH_CONFIG_DMA_CREATOR, config);
    const gpr save = aero_audio_allocate(rdram, ctx, heap, 1, SAVE_SIZE);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_save_filter), save, 0, 0, 0);
    MEM_W(SYNTH_OUTPUT_FILTER, synth) = (int32_t)save;
    create_buses(rdram, ctx, synth, config, heap);

    for (int32_t list = SYNTH_FREE_VOICES; list <= SYNTH_LAME_VOICES; list += VOICE_LIST_SIZE) {
        MEM_W(list + LIST_NEXT, synth) = 0;
        MEM_W(list + LIST_PREVIOUS, synth) = 0;
    }
    const gpr voices = aero_audio_allocate(rdram, ctx, heap, MEM_W(SYNTH_CONFIG_PHYSICAL_VOICES, config), PVOICE_SIZE);
    for (int32_t i = 0; i < MEM_W(SYNTH_CONFIG_PHYSICAL_VOICES, config); ++i) {
        create_voice(rdram, ctx, synth, heap, ADD32(voices, i * PVOICE_SIZE));
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_save_filter), save, FILTER_SET_SOURCE, MEM_W(SYNTH_MAIN_BUS, synth),
                    0);

    const gpr updates = aero_audio_allocate(rdram, ctx, heap, MEM_W(SYNTH_CONFIG_UPDATES, config), PARAMETER_SIZE);
    MEM_W(SYNTH_PARAMETER_LIST, synth) = 0;
    for (int32_t i = 0; i < MEM_W(SYNTH_CONFIG_UPDATES, config); ++i) {
        const gpr update = ADD32(updates, i * PARAMETER_SIZE);
        MEM_W(PARAMETER_NEXT, update) = MEM_W(SYNTH_PARAMETER_LIST, synth);
        MEM_W(SYNTH_PARAMETER_LIST, synth) = (int32_t)update;
    }
    MEM_W(SYNTH_HEAP, synth) = (int32_t)heap;
    ctx->r29 = caller_stack;
}

void aero_create_synthesizer(uint8_t* rdram, recomp_context* ctx) {
    create_synthesizer(rdram, ctx, ctx->r4, ctx->r5);
}

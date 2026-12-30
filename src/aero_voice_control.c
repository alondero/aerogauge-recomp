#include "aero_libaudio.h"

enum {
    STOLEN_VOICE_OFFSET_SAMPLES = 0x200,
    STOLEN_VOICE_FADE_MARGIN_SAMPLES = 0x40,
};

void aero_add_synth_player(uint8_t* rdram, recomp_context* ctx) {
    const gpr synth = ctx->r4;
    const gpr player = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr mask = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), OS_IM_NONE, 0, 0, 0);
    MEM_W(PLAYER_NEXT_CALL_SAMPLES, player) = MEM_W(SYNTH_CURRENT_SAMPLES, synth);
    MEM_W(PLAYER_NEXT, player) = MEM_W(SYNTH_PLAYER_LIST, synth);
    MEM_W(SYNTH_PLAYER_LIST, synth) = (int32_t)player;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), mask, 0, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_close_synthesizer(uint8_t* rdram, recomp_context* ctx) { MEM_W(SYNTH_PLAYER_LIST, ctx->r4) = 0; }

void aero_remove_synth_player(uint8_t* rdram, recomp_context* ctx) {
    const gpr synth = ctx->r4;
    const gpr player = ctx->r5;
    if (MEM_W(SYNTH_PLAYER_LIST, synth) == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const gpr mask = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), OS_IM_NONE, 0, 0, 0);
    gpr previous = ADD32(synth, SYNTH_PLAYER_LIST);
    for (gpr current = MEM_W(PLAYER_NEXT, previous); current != 0; current = MEM_W(PLAYER_NEXT, previous)) {
        if (current == player) {
            MEM_W(PLAYER_NEXT, previous) = MEM_W(PLAYER_NEXT, current);
            MEM_W(PLAYER_NEXT, player) = 0;
            break;
        }
        previous = current;
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), mask, 0, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_set_voice_priority(uint8_t* rdram, recomp_context* ctx) { MEM_H(VOICE_PRIORITY, ctx->r5) = (int16_t)ctx->r6; }

static gpr begin_update(uint8_t* rdram, recomp_context* ctx, gpr synth, gpr voice, int16_t type) {
    if (MEM_W(VOICE_PHYSICAL_VOICE, voice) == 0) return 0;
    LOOKUP_FUNC(AERO_ENTRY(aero_allocate_synth_update))(rdram, ctx);
    const gpr update = ctx->r2;
    if (update == 0) return 0;
    const uint32_t offset = (uint32_t)MEM_W(PVOICE_OFFSET, MEM_W(VOICE_PHYSICAL_VOICE, voice));
    MEM_H(PARAMETER_TYPE, update) = type;
    MEM_W(PARAMETER_TIME, update) = (int32_t)((uint32_t)MEM_W(SYNTH_PARAMETER_SAMPLES, synth) + offset);
    return update;
}

static void send_to_filter(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr update) {
    aero_guest_call(rdram, ctx, MEM_W(FILTER_SET_PARAMETER, filter), filter, FILTER_ADD_UPDATE, update, 0);
}

static void send_update(uint8_t* rdram, recomp_context* ctx, gpr voice, gpr update) {
    MEM_W(PARAMETER_NEXT, update) = 0;
    send_to_filter(rdram, ctx, MEM_W(PVOICE_CHANNEL_KNOB, MEM_W(VOICE_PHYSICAL_VOICE, voice)), update);
}

static uint32_t count_samples(uint8_t* rdram, recomp_context* ctx, gpr synth, gpr microseconds) {
    return (uint32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_microseconds_to_samples), synth, microseconds, 0, 0);
}

void aero_stop_voice(uint8_t* rdram, recomp_context* ctx) {
    const gpr voice = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr update = begin_update(rdram, ctx, ctx->r4, voice, FILTER_STOP_VOICE);
    if (update != 0) send_update(rdram, ctx, voice, update);
    ctx->r29 = caller_stack;
}

void aero_free_voice(uint8_t* rdram, recomp_context* ctx) {
    const gpr synth = ctx->r4;
    const gpr voice = ctx->r5;
    const gpr physical = MEM_W(VOICE_PHYSICAL_VOICE, voice);
    if (physical == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    if (MEM_W(PVOICE_OFFSET, physical) == 0) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_retire_voice), synth, physical, 0, 0);
        MEM_W(VOICE_PHYSICAL_VOICE, voice) = 0;
    } else {
        const gpr update = begin_update(rdram, ctx, synth, voice, FILTER_FREE_VOICE);
        if (update != 0) {
            MEM_W(PARAMETER_DATA, update) = MEM_W(VOICE_PHYSICAL_VOICE, voice);
            send_to_filter(rdram, ctx, MEM_W(PVOICE_CHANNEL_KNOB, MEM_W(VOICE_PHYSICAL_VOICE, voice)), update);
            MEM_W(VOICE_PHYSICAL_VOICE, voice) = 0;
        }
    }
    ctx->r29 = caller_stack;
}

void aero_set_voice_volume(uint8_t* rdram, recomp_context* ctx) {
    const gpr synth = ctx->r4;
    const gpr voice = ctx->r5;
    const int16_t volume = (int16_t)ctx->r6;
    const gpr microseconds = ctx->r7;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const gpr update = begin_update(rdram, ctx, synth, voice, FILTER_SET_VOLUME);
    if (update != 0) {
        MEM_W(PARAMETER_DATA, update) = volume;
        MEM_W(PARAMETER_RAMP_SAMPLES, update) = (int32_t)count_samples(rdram, ctx, synth, microseconds);
        send_update(rdram, ctx, voice, update);
    }
    ctx->r29 = caller_stack;
}

static void set_voice_value(uint8_t* rdram, recomp_context* ctx, int16_t type, int32_t value) {
    const gpr voice = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr update = begin_update(rdram, ctx, ctx->r4, voice, type);
    if (update != 0) {
        MEM_W(PARAMETER_DATA, update) = value;
        send_update(rdram, ctx, voice, update);
    }
    ctx->r29 = caller_stack;
}

void aero_set_voice_pitch(uint8_t* rdram, recomp_context* ctx) {
    set_voice_value(rdram, ctx, FILTER_SET_PITCH, (int32_t)ctx->r6);
}

void aero_set_voice_effect(uint8_t* rdram, recomp_context* ctx) {
    set_voice_value(rdram, ctx, FILTER_SET_EFFECT_MIX, (uint8_t)ctx->r6);
}

void aero_start_voice_with(uint8_t* rdram, recomp_context* ctx) {
    enum {
        VOLUME = STACK_ARGUMENT_HALF(4),
        PAN = STACK_ARGUMENT_BYTE(5),
        EFFECT_MIX = STACK_ARGUMENT_BYTE(6),
        ATTACK_MICROSECONDS = STACK_ARGUMENT(7),
    };
    const gpr synth = ctx->r4;
    const gpr voice = ctx->r5;
    const int32_t wave = (int32_t)ctx->r6;
    const int32_t pitch = (int32_t)ctx->r7;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const gpr update = begin_update(rdram, ctx, synth, voice, FILTER_START_VOICE_WITH_PARAMETERS);
    if (update != 0) {
        MEM_H(START_PARAMETER_UNITY_PITCH, update) = MEM_H(VOICE_UNITY_PITCH, voice);
        MEM_B(START_PARAMETER_PAN, update) = (int8_t)MEM_BU(PAN, caller_stack);
        MEM_B(START_PARAMETER_EFFECT_MIX, update) = (int8_t)MEM_BU(EFFECT_MIX, caller_stack);
        MEM_H(START_PARAMETER_VOLUME, update) = MEM_H(VOLUME, caller_stack);
        MEM_W(PARAMETER_DATA, update) = pitch;
        MEM_W(START_PARAMETER_ATTACK_SAMPLES, update) =
            (int32_t)count_samples(rdram, ctx, synth, MEM_W(ATTACK_MICROSECONDS, caller_stack));
        MEM_W(START_PARAMETER_WAVE_TABLE, update) = wave;
        send_update(rdram, ctx, voice, update);
    }
    ctx->r29 = caller_stack;
}

static void use_physical_voice(uint8_t* rdram, gpr synth, gpr physical, gpr result) {
    POINTEE_W(result) = (int32_t)physical;
    aero_list_unlink(rdram, physical);
    aero_list_insert_after(rdram, physical, ADD32(synth, SYNTH_ALLOCATED_VOICES));
}

static int find_physical_voice(uint8_t* rdram, gpr synth, gpr result, int32_t priority) {
    const gpr retired = MEM_W(SYNTH_LAME_VOICES, synth);
    const gpr available = retired != 0 ? retired : (gpr)MEM_W(SYNTH_FREE_VOICES, synth);
    if (available != 0) {
        use_physical_voice(rdram, synth, available, result);
        return 0;
    }
    int stolen = 0;
    for (gpr physical = MEM_W(SYNTH_ALLOCATED_VOICES, synth); physical != 0; physical = MEM_W(LIST_NEXT, physical)) {
        if (MEM_H(VOICE_PRIORITY, MEM_W(PVOICE_VIRTUAL_VOICE, physical)) > priority) continue;
        if (MEM_W(PVOICE_OFFSET, physical) != 0) continue;
        POINTEE_W(result) = (int32_t)physical;
        priority = MEM_H(VOICE_PRIORITY, MEM_W(PVOICE_VIRTUAL_VOICE, physical));
        stolen = 1;
    }
    return stolen;
}

void aero_find_voice_channel(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = find_physical_voice(rdram, ctx->r4, ctx->r5, (int16_t)ctx->r6);
}

static void silence_stolen_voice(uint8_t* rdram, recomp_context* ctx, gpr synth, gpr physical) {
    const gpr filter = MEM_W(PVOICE_CHANNEL_KNOB, physical);
    MEM_W(PVOICE_OFFSET, physical) = STOLEN_VOICE_OFFSET_SAMPLES;
    MEM_W(VOICE_PHYSICAL_VOICE, MEM_W(PVOICE_VIRTUAL_VOICE, physical)) = 0;
    LOOKUP_FUNC(AERO_ENTRY(aero_allocate_synth_update))(rdram, ctx);
    const gpr fade = ctx->r2;
    const int32_t now = MEM_W(SYNTH_PARAMETER_SAMPLES, synth);
    MEM_H(PARAMETER_TYPE, fade) = FILTER_SET_VOLUME;
    MEM_W(PARAMETER_DATA, fade) = 0;
    MEM_W(PARAMETER_TIME, fade) = now;
    MEM_W(PARAMETER_RAMP_SAMPLES, fade) = MEM_W(PVOICE_OFFSET, physical) - STOLEN_VOICE_FADE_MARGIN_SAMPLES;
    send_to_filter(rdram, ctx, filter, fade);

    LOOKUP_FUNC(AERO_ENTRY(aero_allocate_synth_update))(rdram, ctx);
    const gpr stop = ctx->r2;
    if (stop == 0) return;
    const uint32_t time = (uint32_t)MEM_W(SYNTH_PARAMETER_SAMPLES, synth) + (uint32_t)MEM_W(PVOICE_OFFSET, physical);
    MEM_H(PARAMETER_TYPE, stop) = FILTER_STOP_VOICE;
    MEM_W(PARAMETER_NEXT, stop) = 0;
    MEM_W(PARAMETER_TIME, stop) = (int32_t)time;
    send_to_filter(rdram, ctx, filter, stop);
}

void aero_allocate_voice(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30, RESULT = 0x2C };
    const gpr synth = ctx->r4;
    const gpr voice = ctx->r5;
    const gpr config = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr result = ADD32(ctx->r29, RESULT);
    POINTEE_W(result) = 0;
    MEM_H(VOICE_PRIORITY, voice) = MEM_H(VOICE_CONFIG_PRIORITY, config);
    const int16_t fixed_pitch = MEM_BU(VOICE_CONFIG_UNITY_PITCH, config);
    MEM_W(VOICE_WAVE_TABLE, voice) = 0;
    MEM_H(VOICE_UNITY_PITCH, voice) = fixed_pitch;
    const int16_t effect_bus = MEM_H(VOICE_CONFIG_EFFECT_BUS, config);
    MEM_H(VOICE_STATE, voice) = PLAYBACK_STOPPED;
    MEM_W(VOICE_PHYSICAL_VOICE, voice) = 0;
    MEM_H(VOICE_EFFECT_BUS, voice) = effect_bus;

    const int stolen = find_physical_voice(rdram, synth, result, MEM_H(VOICE_CONFIG_PRIORITY, config));
    const gpr physical = POINTEE_W(result);
    if (physical != 0) {
        if (stolen) silence_stolen_voice(rdram, ctx, synth, physical);
        else MEM_W(PVOICE_OFFSET, physical) = 0;
        MEM_W(PVOICE_VIRTUAL_VOICE, physical) = (int32_t)voice;
        MEM_W(VOICE_PHYSICAL_VOICE, voice) = (int32_t)physical;
    }
    ctx->r2 = physical != 0;
    ctx->r29 = caller_stack;
}

void aero_start_voice_wave(uint8_t* rdram, recomp_context* ctx) {
    const gpr synth = ctx->r4;
    const gpr voice = ctx->r5;
    const int32_t wave = (int32_t)ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr update = begin_update(rdram, ctx, synth, voice, FILTER_START_VOICE);
    if (update != 0) {
        MEM_W(PARAMETER_DATA, update) = wave;
        MEM_H(START_PARAMETER_UNITY_PITCH, update) = MEM_H(VOICE_UNITY_PITCH, voice);
        send_update(rdram, ctx, voice, update);
    }
    ctx->r29 = caller_stack;
}

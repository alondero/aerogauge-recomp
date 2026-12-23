#include "aero_audio_list.h"
#include "aero_guest_sdk.h"

#define SET_INTERRUPT_MASK AERO_ADDR(0x8006AB10u, 0x8006B5A0u)
#define ALLOCATE_UPDATE    AERO_ADDR(0x80068100u, 0x80068B90u)
#define RETIRE_VOICE       AERO_ADDR(0x80068050u, 0x80068AE0u)
#define COUNT_SAMPLES      AERO_ADDR(0x80067FF8u, 0x80068A88u)

enum {
    SYNTH_PLAYERS = 0x00,
    SYNTH_FREE_VOICES = 0x04,
    SYNTH_USED_VOICES = 0x0C,
    SYNTH_RETIRED_VOICES = 0x14,
    SYNTH_UPDATE_SAMPLES = 0x1C,
    SYNTH_SAMPLES = 0x20,

    PLAYER_CALL_TIME = 0x10,

    VOICE_CHANNEL = 0x08,
    VOICE_WAVE = 0x0C,
    VOICE_STATE = 0x14,
    VOICE_PRIORITY = 0x16,
    VOICE_EFFECT_BUS = 0x18,
    VOICE_FIXED_PITCH = 0x1A,

    CHANNEL_VOICE = 0x08,
    CHANNEL_FILTER = 0x0C,
    CHANNEL_OFFSET = 0xD8,

    CONFIG_PRIORITY = 0x00,
    CONFIG_EFFECT_BUS = 0x02,
    CONFIG_FIXED_PITCH = 0x04,

    FILTER_SET = 0x08,
    FILTER_ADD_UPDATE = 3,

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
    UPDATE_SET_PITCH = 7,
    UPDATE_SET_VOLUME = 11,
    UPDATE_START = 13,
    UPDATE_START_WAVE = 14,
    UPDATE_STOP = 15,
    UPDATE_SET_EFFECT = 16,

    STOLEN_OFFSET = 0x200,
    STOLEN_FADE_MARGIN = 0x40,
};

void aero_add_synth_player(uint8_t* rdram, recomp_context* ctx) {
    const gpr synth = ctx->r4;
    const gpr player = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr mask = aero_guest_result(rdram, ctx, SET_INTERRUPT_MASK, 1, 0, 0, 0);
    MEM_W(PLAYER_CALL_TIME, player) = MEM_W(SYNTH_SAMPLES, synth);
    MEM_W(0, player) = MEM_W(SYNTH_PLAYERS, synth);
    MEM_W(SYNTH_PLAYERS, synth) = (int32_t)player;
    aero_guest_call(rdram, ctx, SET_INTERRUPT_MASK, mask, 0, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_close_synthesizer(uint8_t* rdram, recomp_context* ctx) { MEM_W(SYNTH_PLAYERS, ctx->r4) = 0; }

void aero_remove_synth_player(uint8_t* rdram, recomp_context* ctx) {
    const gpr synth = ctx->r4;
    const gpr player = ctx->r5;
    if (MEM_W(SYNTH_PLAYERS, synth) == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const gpr mask = aero_guest_result(rdram, ctx, SET_INTERRUPT_MASK, 1, 0, 0, 0);
    gpr previous = ADD32(synth, SYNTH_PLAYERS);
    for (gpr current = MEM_W(0, previous); current != 0; current = MEM_W(0, previous)) {
        if (current == player) {
            MEM_W(0, previous) = MEM_W(0, current);
            MEM_W(0, player) = 0;
            break;
        }
        previous = current;
    }
    aero_guest_call(rdram, ctx, SET_INTERRUPT_MASK, mask, 0, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_set_voice_priority(uint8_t* rdram, recomp_context* ctx) { MEM_H(VOICE_PRIORITY, ctx->r5) = (int16_t)ctx->r6; }

static gpr begin_update(uint8_t* rdram, recomp_context* ctx, gpr synth, gpr voice, int16_t type) {
    if (MEM_W(VOICE_CHANNEL, voice) == 0) return 0;
    LOOKUP_FUNC(ALLOCATE_UPDATE)(rdram, ctx);
    const gpr update = ctx->r2;
    if (update == 0) return 0;
    const uint32_t offset = (uint32_t)MEM_W(CHANNEL_OFFSET, MEM_W(VOICE_CHANNEL, voice));
    MEM_H(UPDATE_TYPE, update) = type;
    MEM_W(UPDATE_TIME, update) = (int32_t)((uint32_t)MEM_W(SYNTH_UPDATE_SAMPLES, synth) + offset);
    return update;
}

static void send_to_filter(uint8_t* rdram, recomp_context* ctx, gpr filter, gpr update) {
    aero_guest_call(rdram, ctx, MEM_W(FILTER_SET, filter), filter, FILTER_ADD_UPDATE, update, 0);
}

static void send_update(uint8_t* rdram, recomp_context* ctx, gpr voice, gpr update) {
    MEM_W(UPDATE_NEXT, update) = 0;
    send_to_filter(rdram, ctx, MEM_W(CHANNEL_FILTER, MEM_W(VOICE_CHANNEL, voice)), update);
}

static uint32_t count_samples(uint8_t* rdram, recomp_context* ctx, gpr synth, gpr microseconds) {
    return (uint32_t)aero_guest_result(rdram, ctx, COUNT_SAMPLES, synth, microseconds, 0, 0);
}

void aero_stop_voice(uint8_t* rdram, recomp_context* ctx) {
    const gpr voice = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr update = begin_update(rdram, ctx, ctx->r4, voice, UPDATE_STOP);
    if (update != 0) send_update(rdram, ctx, voice, update);
    ctx->r29 = caller_stack;
}

void aero_free_voice(uint8_t* rdram, recomp_context* ctx) {
    const gpr synth = ctx->r4;
    const gpr voice = ctx->r5;
    const gpr channel = MEM_W(VOICE_CHANNEL, voice);
    if (channel == 0) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    if (MEM_W(CHANNEL_OFFSET, channel) == 0) {
        aero_guest_call(rdram, ctx, RETIRE_VOICE, synth, channel, 0, 0);
        MEM_W(VOICE_CHANNEL, voice) = 0;
    } else {
        const gpr update = begin_update(rdram, ctx, synth, voice, UPDATE_FREE);
        if (update != 0) {
            MEM_W(UPDATE_VALUE, update) = MEM_W(VOICE_CHANNEL, voice);
            send_to_filter(rdram, ctx, MEM_W(CHANNEL_FILTER, MEM_W(VOICE_CHANNEL, voice)), update);
            MEM_W(VOICE_CHANNEL, voice) = 0;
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
    const gpr update = begin_update(rdram, ctx, synth, voice, UPDATE_SET_VOLUME);
    if (update != 0) {
        MEM_W(UPDATE_VALUE, update) = volume;
        MEM_W(UPDATE_DURATION, update) = (int32_t)count_samples(rdram, ctx, synth, microseconds);
        send_update(rdram, ctx, voice, update);
    }
    ctx->r29 = caller_stack;
}

static void set_voice_value(uint8_t* rdram, recomp_context* ctx, int16_t type, int32_t value) {
    const gpr voice = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr update = begin_update(rdram, ctx, ctx->r4, voice, type);
    if (update != 0) {
        MEM_W(UPDATE_VALUE, update) = value;
        send_update(rdram, ctx, voice, update);
    }
    ctx->r29 = caller_stack;
}

void aero_set_voice_pitch(uint8_t* rdram, recomp_context* ctx) {
    set_voice_value(rdram, ctx, UPDATE_SET_PITCH, (int32_t)ctx->r6);
}

void aero_set_voice_effect(uint8_t* rdram, recomp_context* ctx) {
    set_voice_value(rdram, ctx, UPDATE_SET_EFFECT, (uint8_t)ctx->r6);
}

void aero_start_voice_with(uint8_t* rdram, recomp_context* ctx) {
    enum { VOLUME = 0x12, PAN = 0x17, EFFECT = 0x1B, ATTACK = 0x1C };
    const gpr synth = ctx->r4;
    const gpr voice = ctx->r5;
    const int32_t wave = (int32_t)ctx->r6;
    const int32_t pitch = (int32_t)ctx->r7;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const gpr update = begin_update(rdram, ctx, synth, voice, UPDATE_START);
    if (update != 0) {
        MEM_H(UPDATE_FIXED_PITCH, update) = MEM_H(VOICE_FIXED_PITCH, voice);
        MEM_B(UPDATE_PAN, update) = (int8_t)MEM_BU(PAN, caller_stack);
        MEM_B(UPDATE_EFFECT, update) = (int8_t)MEM_BU(EFFECT, caller_stack);
        MEM_H(UPDATE_VOLUME, update) = MEM_H(VOLUME, caller_stack);
        MEM_W(UPDATE_VALUE, update) = pitch;
        MEM_W(UPDATE_ATTACK, update) = (int32_t)count_samples(rdram, ctx, synth, MEM_W(ATTACK, caller_stack));
        MEM_W(UPDATE_WAVE, update) = wave;
        send_update(rdram, ctx, voice, update);
    }
    ctx->r29 = caller_stack;
}

static void use_channel(uint8_t* rdram, gpr synth, gpr channel, gpr result) {
    MEM_W(0, result) = (int32_t)channel;
    aero_list_unlink(rdram, channel);
    aero_list_insert_after(rdram, channel, ADD32(synth, SYNTH_USED_VOICES));
}

static int find_channel(uint8_t* rdram, gpr synth, gpr result, int32_t priority) {
    const gpr retired = MEM_W(SYNTH_RETIRED_VOICES, synth);
    const gpr available = retired != 0 ? retired : (gpr)MEM_W(SYNTH_FREE_VOICES, synth);
    if (available != 0) {
        use_channel(rdram, synth, available, result);
        return 0;
    }
    int stolen = 0;
    for (gpr channel = MEM_W(SYNTH_USED_VOICES, synth); channel != 0; channel = MEM_W(LIST_NEXT, channel)) {
        if (MEM_H(VOICE_PRIORITY, MEM_W(CHANNEL_VOICE, channel)) > priority) continue;
        if (MEM_W(CHANNEL_OFFSET, channel) != 0) continue;
        MEM_W(0, result) = (int32_t)channel;
        priority = MEM_H(VOICE_PRIORITY, MEM_W(CHANNEL_VOICE, channel));
        stolen = 1;
    }
    return stolen;
}

void aero_find_voice_channel(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = find_channel(rdram, ctx->r4, ctx->r5, (int16_t)ctx->r6);
}

static void silence_stolen_channel(uint8_t* rdram, recomp_context* ctx, gpr synth, gpr channel) {
    const gpr filter = MEM_W(CHANNEL_FILTER, channel);
    MEM_W(CHANNEL_OFFSET, channel) = STOLEN_OFFSET;
    MEM_W(VOICE_CHANNEL, MEM_W(CHANNEL_VOICE, channel)) = 0;
    LOOKUP_FUNC(ALLOCATE_UPDATE)(rdram, ctx);
    const gpr fade = ctx->r2;
    const int32_t now = MEM_W(SYNTH_UPDATE_SAMPLES, synth);
    MEM_H(UPDATE_TYPE, fade) = UPDATE_SET_VOLUME;
    MEM_W(UPDATE_VALUE, fade) = 0;
    MEM_W(UPDATE_TIME, fade) = now;
    MEM_W(UPDATE_DURATION, fade) = MEM_W(CHANNEL_OFFSET, channel) - STOLEN_FADE_MARGIN;
    send_to_filter(rdram, ctx, filter, fade);

    LOOKUP_FUNC(ALLOCATE_UPDATE)(rdram, ctx);
    const gpr stop = ctx->r2;
    if (stop == 0) return;
    const uint32_t time = (uint32_t)MEM_W(SYNTH_UPDATE_SAMPLES, synth) + (uint32_t)MEM_W(CHANNEL_OFFSET, channel);
    MEM_H(UPDATE_TYPE, stop) = UPDATE_STOP;
    MEM_W(UPDATE_NEXT, stop) = 0;
    MEM_W(UPDATE_TIME, stop) = (int32_t)time;
    send_to_filter(rdram, ctx, filter, stop);
}

void aero_allocate_voice(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30, RESULT = 0x2C };
    const gpr synth = ctx->r4;
    const gpr voice = ctx->r5;
    const gpr config = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr result = ADD32(ctx->r29, RESULT);
    MEM_W(0, result) = 0;
    MEM_H(VOICE_PRIORITY, voice) = MEM_H(CONFIG_PRIORITY, config);
    const int16_t fixed_pitch = MEM_BU(CONFIG_FIXED_PITCH, config);
    MEM_W(VOICE_WAVE, voice) = 0;
    MEM_H(VOICE_FIXED_PITCH, voice) = fixed_pitch;
    const int16_t effect_bus = MEM_H(CONFIG_EFFECT_BUS, config);
    MEM_H(VOICE_STATE, voice) = 0;
    MEM_W(VOICE_CHANNEL, voice) = 0;
    MEM_H(VOICE_EFFECT_BUS, voice) = effect_bus;

    const int stolen = find_channel(rdram, synth, result, MEM_H(CONFIG_PRIORITY, config));
    const gpr channel = MEM_W(0, result);
    if (channel != 0) {
        if (stolen) silence_stolen_channel(rdram, ctx, synth, channel);
        else MEM_W(CHANNEL_OFFSET, channel) = 0;
        MEM_W(CHANNEL_VOICE, channel) = (int32_t)voice;
        MEM_W(VOICE_CHANNEL, voice) = (int32_t)channel;
    }
    ctx->r2 = channel != 0;
    ctx->r29 = caller_stack;
}

void aero_start_voice_wave(uint8_t* rdram, recomp_context* ctx) {
    const gpr synth = ctx->r4;
    const gpr voice = ctx->r5;
    const int32_t wave = (int32_t)ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr update = begin_update(rdram, ctx, synth, voice, UPDATE_START_WAVE);
    if (update != 0) {
        MEM_W(UPDATE_VALUE, update) = wave;
        MEM_H(UPDATE_FIXED_PITCH, update) = MEM_H(VOICE_FIXED_PITCH, voice);
        send_update(rdram, ctx, voice, update);
    }
    ctx->r29 = caller_stack;
}

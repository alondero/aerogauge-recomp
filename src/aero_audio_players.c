#include "aero_audio_buses.h"
#include "aero_audio_library.h"
#include "aero_guest_assets.h"
#include "aero_libaudio.h"

enum {
    AUDIO_HEAP_SIZE = 0x41EB0,
    AUDIO_THREAD_PRIORITY = 12,
    OUTPUT_RATE = 22050,
    FRAMES_PER_FIELD = 1,
    COMMAND_LIST_LENGTH = 0x1000,

    VOICE_COUNT = 30,
    UPDATE_COUNT = 256,
    CHANNEL_COUNT = 17,
    DEBUG_ALL = SEQPLAYER_DEBUG_NO_SOUND | SEQPLAYER_DEBUG_NOTE_OVERLOAD | SEQPLAYER_DEBUG_NO_VOICE,
    SEQUENCE_FILE_HEADER_SIZE = SEQUENCE_FILE_ENTRIES,

    SEQUENCE_DATA_SIZE = 20000,
    DMA_MESSAGE_SIZE = 0x18,
    DEFAULT_VOLUME = 0x6E14,
    DEFAULT_ENGINE_VOLUME = 0x6312,
    ENGINE_VOLUME = 0x7332,
    ENGINE_SLOT_COUNT = 2,
    FRAMES_PER_SECOND = 30,
};

typedef enum {
    CHANGE_NONE, CHANGE_STOP, CHANGE_PLAY, CHANGE_WAIT_FOR_STOP, CHANGE_WAIT_FOR_LOAD,
} PlayerChange;

typedef enum {
    TREMOLO_SINE = 1, TREMOLO_SQUARE = 2, TREMOLO_FALLING_SAW = 3, TREMOLO_RISING_SAW = 4,
    VIBRATO_SINE = 0x80, VIBRATO_SQUARE = 0x81, VIBRATO_FALLING_SAW = 0x82, VIBRATO_RISING_SAW = 0x83,
} OscillatorType;

enum {
    OSCILLATOR_NEXT = 0x00,
    OSCILLATOR_TYPE = 0x04,
    OSCILLATOR_IS_LOW = 0x05,
    OSCILLATOR_PERIOD = 0x06,
    OSCILLATOR_POSITION = 0x08,

    TREMOLO_SINE_DEPTH = 0x0C,
    TREMOLO_SINE_BASE = 0x0D,
    TREMOLO_SQUARE_FIELD_0C = 0x0C,
    TREMOLO_SQUARE_HIGH = 0x0D,
    TREMOLO_SQUARE_LOW = 0x0E,
    TREMOLO_SAW_BASE = 0x0C,
    TREMOLO_SAW_DEPTH = 0x0D,
    VIBRATO_SINE_DEPTH = 0x0C,
    VIBRATO_SQUARE_LOW = 0x0C,
    VIBRATO_SQUARE_HIGH = 0x10,
    VIBRATO_SAW_BASE = 0x0C,
    VIBRATO_SAW_RANGE = 0x10,

    TREMOLO_MAXIMUM = 0x7F,
    SINE_LONGEST_PERIOD = 0x103,
    LONGEST_PERIOD = 0x100,
    MICROSECONDS_PER_DELAY = 0x4000,
};

static const double TURN = 6.2831853;

typedef struct { int32_t rom_start, rom_end; } RomRange;

static gpr load_bank(uint8_t* rdram, recomp_context* ctx, gpr holder, RomRange control) {
    const int32_t size = control.rom_end - control.rom_start;
    const gpr bank = aero_audio_allocate(rdram, ctx, AUDIO_HEAP, 1, size);
    POINTEE_W(holder) = (int32_t)bank;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_read_cartridge), control.rom_start, bank, size, ctx->r7);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_relocate_bank_file), POINTEE_W(holder), control.rom_end, 0, ctx->r7);
    return POINTEE_W(holder);
}

void aero_init_audio(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x38, SETTINGS = 0x28 };
    const RomRange music = {MUSIC_BANK_ROM_START, MUSIC_BANK_ROM_END};
    const RomRange effects = {EFFECT_BANK_ROM_START, EFFECT_BANK_ROM_END};
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_audio_heap), AUDIO_HEAP, AUDIO_HEAP_MEMORY, AUDIO_HEAP_SIZE, 0);
    load_bank(rdram, ctx, MUSIC_BANK, music);
    load_bank(rdram, ctx, EFFECT_BANK, effects);

    const gpr synth_config = SYNTHESIZER_CONFIG;
    MEM_W(SYNTH_CONFIG_VIRTUAL_VOICES, synth_config) = VOICE_COUNT;
    MEM_W(SYNTH_CONFIG_PHYSICAL_VOICES, synth_config) = VOICE_COUNT;
    MEM_W(SYNTH_CONFIG_UPDATES, synth_config) = UPDATE_COUNT;
    MEM_W(SYNTH_CONFIG_DMA_CREATOR, synth_config) = 0;
    MEM_B(SYNTH_CONFIG_EFFECT_TYPE, synth_config) = EFFECT_TYPE_NONE;
    MEM_W(SYNTH_CONFIG_OUTPUT_RATE, synth_config) = 0;
    MEM_W(SYNTH_CONFIG_HEAP, synth_config) = (int32_t)AUDIO_HEAP;

    const gpr settings = ADD32(ctx->r29, SETTINGS);
    MEM_W(AUDIO_SETTINGS_OUTPUT_RATE, settings) = OUTPUT_RATE;
    MEM_W(AUDIO_SETTINGS_FRAMES_PER_FIELD, settings) = FRAMES_PER_FIELD;
    MEM_W(AUDIO_SETTINGS_COMMAND_CAPACITY, settings) = COMMAND_LIST_LENGTH;
    MEM_B(SOUND_OUTPUT_MODE, SOUND_SETTINGS) = OUTPUT_STEREO;
    aero_start_audio_manager(rdram, ctx, synth_config, AUDIO_THREAD_PRIORITY, settings);
    ctx->r29 = caller_stack;
}

void aero_audio_play_sequence(uint8_t* rdram, uint32_t sequence, uint32_t slot) {
    if ((int32_t)sequence >= MEM_H(SEQUENCE_FILE_SEQUENCE_COUNT, GLOBAL_W(SEQUENCE_FILE))) return;
    if (slot >= SEQUENCE_SLOT_COUNT) return;
    MEM_B(SEQUENCE_NUMBER, aero_sequence_slot(slot)) = (int8_t)sequence;
    MEM_W(SEQUENCE_STATE, aero_sequence_slot(slot)) = CHANGE_PLAY;
}

void aero_play_music_slot(uint8_t* rdram, recomp_context* ctx) {
    aero_audio_play_sequence(rdram, (uint8_t)ctx->r4, (uint8_t)ctx->r5);
}

void aero_audio_stop_sequence(uint8_t* rdram, uint32_t slot) {
    if (slot < SEQUENCE_SLOT_COUNT) MEM_W(SEQUENCE_STATE, aero_sequence_slot(slot)) = CHANGE_STOP;
}

void aero_stop_music_slot(uint8_t* rdram, recomp_context* ctx) {
    aero_audio_stop_sequence(rdram, (uint8_t)ctx->r4);
}

static void create_sequence_slot(uint8_t* rdram, recomp_context* ctx, uint32_t index) {
    const gpr config = aero_audio_allocate(rdram, ctx, AUDIO_HEAP, 1, SEQPLAYER_CONFIG_SIZE);
    MEM_W(SEQPLAYER_CONFIG_MAXIMUM_VOICES, config) = VOICE_COUNT;
    MEM_W(SEQPLAYER_CONFIG_MAXIMUM_EVENTS, config) = UPDATE_COUNT;
    MEM_B(SEQPLAYER_CONFIG_MAXIMUM_CHANNELS, config) = CHANNEL_COUNT;
    MEM_W(SEQPLAYER_CONFIG_HEAP, config) = (int32_t)AUDIO_HEAP;
    MEM_W(SEQPLAYER_CONFIG_START_OSCILLATOR, config) = (int32_t)AERO_ENTRY(aero_create_oscillator);
    MEM_W(SEQPLAYER_CONFIG_UPDATE_OSCILLATOR, config) = (int32_t)AERO_ENTRY(aero_update_oscillator);
    MEM_W(SEQPLAYER_CONFIG_STOP_OSCILLATOR, config) = (int32_t)AERO_ENTRY(aero_destroy_oscillator);
    MEM_B(SEQPLAYER_CONFIG_DEBUG_FLAGS, config) = DEBUG_ALL;

    const gpr player = aero_audio_allocate(rdram, ctx, AUDIO_HEAP, 1, COMPRESSED_SEQPLAYER_SIZE);
    const gpr sequence = aero_audio_allocate(rdram, ctx, AUDIO_HEAP, 1, COMPRESSED_SEQUENCE_SIZE);
    const gpr data = aero_audio_allocate(rdram, ctx, AUDIO_HEAP, 1, SEQUENCE_DATA_SIZE);
    const gpr message = aero_audio_allocate(rdram, ctx, AUDIO_HEAP, 1, DMA_MESSAGE_SIZE);
    const gpr slot = aero_sequence_slot(index);
    MEM_H(SEQUENCE_VOLUME, slot) = DEFAULT_VOLUME;
    MEM_H(MUSIC_VOLUME + index * HALF_BYTES, SOUND_SETTINGS) = DEFAULT_VOLUME;
    MEM_B(SEQUENCE_NUMBER, slot) = 0;
    MEM_W(SEQUENCE_STATE, slot) = CHANGE_NONE;
    MEM_W(SEQUENCE_PLAYER, slot) = (int32_t)player;
    MEM_W(SEQUENCE_OBJECT, slot) = (int32_t)sequence;
    MEM_W(SEQUENCE_DATA, slot) = (int32_t)data;
    MEM_B(SEQUENCE_PAN, slot) = PAN_CENTER;
    MEM_B(SEQUENCE_MIX, slot) = 0;
    MEM_B(SEQUENCE_FIELD_18, slot) = DEFAULT_PRIORITY;
    MEM_W(SEQUENCE_DMA_MESSAGE, slot) = (int32_t)message;
    aero_init_sequence_player(rdram, ctx, player, config);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_sequencer_bank), player,
                    MEM_W(BANK_FILE_BANKS, GLOBAL_W(MUSIC_BANK)), 0, 0);
}

static void load_sequence_file(uint8_t* rdram, recomp_context* ctx) {
    const gpr header = aero_audio_allocate(rdram, ctx, AUDIO_HEAP, 1, SEQUENCE_FILE_HEADER_SIZE);
    GLOBAL_W(SEQUENCE_FILE) = (int32_t)header;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_read_cartridge), SEQUENCE_FILE_ROM_START, header,
                    SEQUENCE_FILE_HEADER_SIZE, 0);
    const int32_t count = MEM_H(SEQUENCE_FILE_SEQUENCE_COUNT, GLOBAL_W(SEQUENCE_FILE));
    const int32_t size = count * SEQUENCE_ENTRY_SIZE + SEQUENCE_FILE_HEADER_SIZE;
    const gpr file = aero_audio_allocate(rdram, ctx, AUDIO_HEAP, 1, size);
    GLOBAL_W(SEQUENCE_FILE) = (int32_t)file;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_read_cartridge), SEQUENCE_FILE_ROM_START, file, size, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_relocate_sequence_file), GLOBAL_W(SEQUENCE_FILE),
                    SEQUENCE_FILE_ROM_START, 0, 0);
}

void aero_init_sequence_slots(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x48);
    for (uint32_t i = 0; i < SEQUENCE_SLOT_COUNT; ++i) create_sequence_slot(rdram, ctx, i);
    load_sequence_file(rdram, ctx);
    const gpr messages = aero_audio_allocate(rdram, ctx, AUDIO_HEAP, 1, POINTER_BYTES);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), SEQUENCE_DMA_QUEUE, messages, 1, 0);
    ctx->r29 = caller_stack;
}

static void load_sequence(uint8_t* rdram, recomp_context* ctx, uint32_t index) {
    enum { FRAME = 0x40, READ_FROM_ROM = 0, NORMAL_PRIORITY = 0 };
    const gpr slot = aero_sequence_slot(index);
    const gpr entry = ADD32(GLOBAL_W(SEQUENCE_FILE), MEM_BU(SEQUENCE_NUMBER, slot) * SEQUENCE_ENTRY_SIZE);
    const uint32_t length = (uint32_t)MEM_W(SEQUENCE_FILE_ENTRIES + SEQUENCE_ENTRY_LENGTH, entry);
    const int32_t even_length = (int32_t)(length + (length & 1));
    const gpr rom_address = MEM_W(SEQUENCE_FILE_ENTRIES + SEQUENCE_ENTRY_OFFSET, entry);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osInvalDCache), MEM_W(SEQUENCE_DATA, slot), even_length, 0, 0);
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = MEM_W(SEQUENCE_DATA, slot);
    MEM_W(STACK_ARGUMENT(5), ctx->r29) = even_length;
    MEM_W(STACK_ARGUMENT(6), ctx->r29) = (int32_t)SEQUENCE_DMA_QUEUE;
    aero_guest_call(rdram, ctx, AERO_ENTRY(osPiStartDma), MEM_W(SEQUENCE_DMA_MESSAGE, slot), NORMAL_PRIORITY,
                    READ_FROM_ROM, rom_address);
    ctx->r29 = caller_stack;
}

void aero_load_sequence(uint8_t* rdram, recomp_context* ctx) {
    load_sequence(rdram, ctx, (uint8_t)ctx->r4);
}

static void start_loaded_sequence(uint8_t* rdram, recomp_context* ctx, gpr slot, gpr player) {
    enum { MESSAGE = 0x48, EMPTY = -1 };
    const gpr message = ADD32(ctx->r29, MESSAGE);
    for (int32_t i = 0; i < SEQUENCE_SLOT_COUNT; ++i) {
        const gpr received = aero_guest_result(rdram, ctx, AERO_ENTRY(osRecvMesg), SEQUENCE_DMA_QUEUE, message,
                                               OS_MESG_NOBLOCK, 0);
        if ((int32_t)received == EMPTY) return;
        if (POINTEE_W(message) != MEM_W(SEQUENCE_DMA_MESSAGE, slot)) continue;
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_open_sequence), MEM_W(SEQUENCE_OBJECT, slot),
                        MEM_W(SEQUENCE_DATA, slot), 0, 0);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_player_sequence), player, MEM_W(SEQUENCE_OBJECT, slot), 0, 0);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_play_sequence), player, 0, 0, 0);
        MEM_W(SEQUENCE_STATE, slot) = CHANGE_NONE;
    }
}

static int32_t sequence_volume(uint8_t* rdram, gpr slot, gpr player) {
    const int32_t change = MEM_W(SEQUENCE_STATE, slot);
    AeroMusicState state = {AERO_MUSIC_KEEP, MEM_BU(SEQUENCE_NUMBER, slot),
                            MEM_W(SEQPLAYER_STATE, player) == PLAYBACK_PLAYING, 0.0f};
    if (change == CHANGE_STOP) state.change = AERO_MUSIC_STOP;
    if (change == CHANGE_PLAY) state.change = AERO_MUSIC_PLAY;
    return aero_music_bus_volume(&state, MEM_H(SEQUENCE_VOLUME, slot));
}

static void update_sequences(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x50, MESSAGE = 0x48 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    MEM_W(MESSAGE, ctx->r29) = 0;
    for (uint32_t i = 0; i < SEQUENCE_SLOT_COUNT; ++i) {
        const gpr slot = aero_sequence_slot(i);
        const gpr player = MEM_W(SEQUENCE_PLAYER, slot);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_player_volume), player, sequence_volume(rdram, slot, player), 0,
                        0);
        switch (MEM_W(SEQUENCE_STATE, slot)) {
            case CHANGE_STOP:
                aero_guest_call(rdram, ctx, AERO_ENTRY(aero_stop_sequence), player, 0, 0, 0);
                MEM_W(SEQUENCE_STATE, slot) = CHANGE_NONE;
                break;
            case CHANGE_PLAY:
                if (MEM_W(SEQPLAYER_STATE, player) != PLAYBACK_STOPPED) {
                    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_stop_sequence), player, 0, 0, 0);
                    MEM_W(SEQUENCE_STATE, slot) = CHANGE_WAIT_FOR_STOP;
                } else {
                    load_sequence(rdram, ctx, i);
                    MEM_W(SEQUENCE_STATE, slot) = CHANGE_WAIT_FOR_LOAD;
                }
                break;
            case CHANGE_WAIT_FOR_STOP:
                if (MEM_W(SEQPLAYER_STATE, player) != PLAYBACK_STOPPED) break;
                load_sequence(rdram, ctx, i);
                MEM_W(SEQUENCE_STATE, slot) = CHANGE_WAIT_FOR_LOAD;
                break;
            case CHANGE_WAIT_FOR_LOAD:
                start_loaded_sequence(rdram, ctx, slot, player);
                break;
            default:
                break;
        }
    }
    ctx->r29 = caller_stack;
}

void aero_update_sequences(uint8_t* rdram, recomp_context* ctx) {
    update_sequences(rdram, ctx);
}

static float depth_to_cents(uint32_t depth) {
    float power = 1.03099298f;
    float cents = 1.0f;
    for (; depth != 0; depth >>= 1) {
        if ((depth & 1) != 0) cents *= power;
        power *= power;
    }
    return cents;
}

void aero_depth_to_cents(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->f0.fl = depth_to_cents((uint8_t)ctx->r4);
}

static void set_oscillator_cycle(uint8_t* rdram, gpr oscillator, int32_t period, int32_t position) {
    MEM_H(OSCILLATOR_POSITION, oscillator) = (int16_t)position;
    MEM_H(OSCILLATOR_PERIOD, oscillator) = (int16_t)period;
}

typedef struct { int32_t field; uint32_t level; } OscillatorLevel;

static void set_levels(uint8_t* rdram, gpr oscillator, OscillatorLevel first, OscillatorLevel second) {
    MEM_B(first.field, oscillator) = (int8_t)first.level;
    MEM_B(second.field, oscillator) = (int8_t)second.level;
}

static float create_vibrato(uint8_t* rdram, recomp_context* ctx, gpr oscillator, uint32_t type, int32_t depth) {
    const int32_t base = type == VIBRATO_FALLING_SAW ? depth : -depth;
    if (type == VIBRATO_SQUARE) {
        MEM_B(OSCILLATOR_IS_LOW, oscillator) = 0;
        aero_guest_store_f32(rdram, oscillator, VIBRATO_SQUARE_LOW, aero_ratio_from_cents(rdram, ctx, -depth));
        const float high = aero_ratio_from_cents(rdram, ctx, depth);
        aero_guest_store_f32(rdram, oscillator, VIBRATO_SQUARE_HIGH, high);
        return high;
    }
    MEM_W(VIBRATO_SAW_BASE, oscillator) = base;
    MEM_W(VIBRATO_SAW_RANGE, oscillator) = depth * 2;
    return aero_ratio_from_cents(rdram, ctx, base);
}

static int is_oscillator_type(uint32_t type) {
    return (type >= TREMOLO_SINE && type <= TREMOLO_RISING_SAW) ||
           (type >= VIBRATO_SINE && type <= VIBRATO_RISING_SAW);
}

static float create_oscillator(uint8_t* rdram, recomp_context* ctx, gpr oscillator, uint32_t type, int32_t rate,
                               uint32_t depth) {
    const int32_t period = LONGEST_PERIOD - rate;
    switch (type) {
        case TREMOLO_SINE:
            set_oscillator_cycle(rdram, oscillator, SINE_LONGEST_PERIOD - rate, 0);
            set_levels(rdram, oscillator, (OscillatorLevel){TREMOLO_SINE_DEPTH, depth >> 1},
                       (OscillatorLevel){TREMOLO_SINE_BASE, TREMOLO_MAXIMUM - (depth >> 1)});
            return (uint8_t)(TREMOLO_MAXIMUM - (depth >> 1));
        case TREMOLO_SQUARE:
            set_oscillator_cycle(rdram, oscillator, period, period);
            MEM_B(OSCILLATOR_IS_LOW, oscillator) = 0;
            set_levels(rdram, oscillator, (OscillatorLevel){TREMOLO_SQUARE_FIELD_0C, TREMOLO_MAXIMUM},
                       (OscillatorLevel){TREMOLO_SQUARE_HIGH, TREMOLO_MAXIMUM});
            MEM_B(TREMOLO_SQUARE_LOW, oscillator) = (int8_t)(TREMOLO_MAXIMUM - depth);
            return TREMOLO_MAXIMUM;
        case TREMOLO_FALLING_SAW:
            set_oscillator_cycle(rdram, oscillator, period, 0);
            set_levels(rdram, oscillator, (OscillatorLevel){TREMOLO_SAW_BASE, TREMOLO_MAXIMUM},
                       (OscillatorLevel){TREMOLO_SAW_DEPTH, depth});
            return TREMOLO_MAXIMUM;
        case TREMOLO_RISING_SAW:
            set_oscillator_cycle(rdram, oscillator, period, 0);
            set_levels(rdram, oscillator, (OscillatorLevel){TREMOLO_SAW_BASE, TREMOLO_MAXIMUM - depth},
                       (OscillatorLevel){TREMOLO_SAW_DEPTH, depth});
            return (uint8_t)(TREMOLO_MAXIMUM - depth);
        case VIBRATO_SINE:
            set_oscillator_cycle(rdram, oscillator, SINE_LONGEST_PERIOD - rate, 0);
            aero_guest_store_f32(rdram, oscillator, VIBRATO_SINE_DEPTH, depth_to_cents(depth));
            return 1.0f;
        case VIBRATO_SQUARE:
        case VIBRATO_FALLING_SAW:
        case VIBRATO_RISING_SAW:
            set_oscillator_cycle(rdram, oscillator, period, period);
            return create_vibrato(rdram, ctx, oscillator, type, (int32_t)depth_to_cents(depth));
        default:
            return 0.0f;
    }
}

void aero_create_oscillator(uint8_t* rdram, recomp_context* ctx) {
    const gpr initial = ctx->r5;
    const uint32_t type = (uint8_t)ctx->r6;
    const int32_t rate = (uint8_t)ctx->r7;
    const uint32_t depth = MEM_BU(STACK_ARGUMENT_BYTE(4), ctx->r29);
    const gpr oscillator = GLOBAL_W(FREE_OSCILLATORS);
    if (oscillator == 0) {
        ctx->r2 = 0;
        return;
    }
    const int32_t delay = MEM_BU(STACK_ARGUMENT_BYTE(5), ctx->r29) * MICROSECONDS_PER_DELAY;
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    GLOBAL_W(FREE_OSCILLATORS) = MEM_W(OSCILLATOR_NEXT, oscillator);
    MEM_B(OSCILLATOR_TYPE, oscillator) = (int8_t)type;
    POINTEE_W(ctx->r4) = (int32_t)oscillator;
    if (is_oscillator_type(type)) {
        const float value = create_oscillator(rdram, ctx, oscillator, type, rate, depth);
        aero_guest_store_f32(rdram, initial, OSCILLATOR_OUTPUT_LEVEL, value);
    }
    ctx->r2 = delay;
    ctx->r29 = caller_stack;
}

static float advance_oscillator(uint8_t* rdram, gpr oscillator, int restart_at_period) {
    MEM_H(OSCILLATOR_POSITION, oscillator) = MEM_HU(OSCILLATOR_POSITION, oscillator) + 1;
    const int32_t position = MEM_HU(OSCILLATOR_POSITION, oscillator);
    const int32_t period = MEM_HU(OSCILLATOR_PERIOD, oscillator);
    if (position > period || (restart_at_period && position == period)) {
        MEM_H(OSCILLATOR_POSITION, oscillator) = 0;
        return 0.0f / (float)period;
    }
    return (float)position / (float)period;
}

static int toggle_square_half(uint8_t* rdram, gpr oscillator) {
    const int low = MEM_BU(OSCILLATOR_IS_LOW, oscillator) == 0;
    MEM_B(OSCILLATOR_IS_LOW, oscillator) = low;
    return low;
}

static float oscillator_sine(float phase) {
    return aero_sine((float)((double)phase * TURN));
}

static float update_vibrato(uint8_t* rdram, recomp_context* ctx, gpr oscillator, uint32_t type) {
    float cents;
    if (type == VIBRATO_SINE) {
        const float phase = advance_oscillator(rdram, oscillator, 1);
        cents = oscillator_sine(phase) * aero_guest_load_f32(rdram, oscillator, VIBRATO_SINE_DEPTH);
    } else {
        const float phase = advance_oscillator(rdram, oscillator, 0);
        const float offset = phase * (float)MEM_W(VIBRATO_SAW_RANGE, oscillator);
        const float base = (float)MEM_W(VIBRATO_SAW_BASE, oscillator);
        cents = type == VIBRATO_FALLING_SAW ? base - offset : offset + base;
    }
    return aero_ratio_from_cents(rdram, ctx, aero_float_to_integer(cents));
}

void aero_update_oscillator(uint8_t* rdram, recomp_context* ctx) {
    const gpr oscillator = ctx->r4;
    const gpr value = ctx->r5;
    const uint32_t type = MEM_BU(OSCILLATOR_TYPE, oscillator);
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    int32_t steps = 1;
    float phase;
    switch (type) {
        case TREMOLO_SINE:
            phase = oscillator_sine(advance_oscillator(rdram, oscillator, 1));
            aero_guest_store_f32(rdram, value, OSCILLATOR_OUTPUT_LEVEL, (float)MEM_BU(TREMOLO_SINE_BASE, oscillator) +
                                                  (float)MEM_BU(TREMOLO_SINE_DEPTH, oscillator) * phase);
            break;
        case TREMOLO_SQUARE: {
            const int32_t level = toggle_square_half(rdram, oscillator) ? TREMOLO_SQUARE_LOW : TREMOLO_SQUARE_HIGH;
            aero_guest_store_f32(rdram, value, OSCILLATOR_OUTPUT_LEVEL, (float)MEM_BU(level, oscillator));
            steps = MEM_HU(OSCILLATOR_PERIOD, oscillator);
            break;
        }
        case TREMOLO_FALLING_SAW:
        case TREMOLO_RISING_SAW: {
            phase = advance_oscillator(rdram, oscillator, 0) * (float)MEM_BU(TREMOLO_SAW_DEPTH, oscillator);
            const float base = (float)MEM_BU(TREMOLO_SAW_BASE, oscillator);
            aero_guest_store_f32(rdram, value, OSCILLATOR_OUTPUT_LEVEL,
                                 type == TREMOLO_FALLING_SAW ? base - phase : base + phase);
            break;
        }
        case VIBRATO_SQUARE: {
            const int32_t level = toggle_square_half(rdram, oscillator) ? VIBRATO_SQUARE_LOW : VIBRATO_SQUARE_HIGH;
            MEM_W(OSCILLATOR_OUTPUT_LEVEL, value) = MEM_W(level, oscillator);
            steps = MEM_HU(OSCILLATOR_PERIOD, oscillator);
            break;
        }
        case VIBRATO_SINE:
        case VIBRATO_FALLING_SAW:
        case VIBRATO_RISING_SAW:
            aero_guest_store_f32(rdram, value, OSCILLATOR_OUTPUT_LEVEL, update_vibrato(rdram, ctx, oscillator, type));
            break;
        default:
            break;
    }
    ctx->r2 = steps * MICROSECONDS_PER_FRAME;
    ctx->r29 = caller_stack;
}

void aero_destroy_oscillator(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(OSCILLATOR_NEXT, ctx->r4) = GLOBAL_W(FREE_OSCILLATORS);
    GLOBAL_W(FREE_OSCILLATORS) = (int32_t)ctx->r4;
}

void aero_audio_play_effect(uint8_t* rdram, uint32_t sound, uint32_t slot) {
    if ((int32_t)sound >= MEM_H(INSTRUMENT_SOUND_COUNT, GLOBAL_W(EFFECT_INSTRUMENT))) return;
    if (slot >= EFFECT_SLOT_COUNT) return;
    MEM_B(EFFECT_SOUND, aero_effect_slot(slot)) = (int8_t)sound;
    MEM_W(EFFECT_STATE, aero_effect_slot(slot)) = CHANGE_PLAY;
}

void aero_play_effect(uint8_t* rdram, recomp_context* ctx) {
    aero_audio_play_effect(rdram, (uint8_t)ctx->r4, (uint8_t)ctx->r5);
}

void aero_audio_stop_effect(uint8_t* rdram, uint32_t slot) {
    if (slot < EFFECT_SLOT_COUNT) MEM_W(EFFECT_STATE, aero_effect_slot(slot)) = CHANGE_STOP;
}

void aero_stop_effect(uint8_t* rdram, recomp_context* ctx) {
    aero_audio_stop_effect(rdram, (uint8_t)ctx->r4);
}

void aero_audio_stop_all_effects(uint8_t* rdram) {
    for (uint32_t i = 0; i < EFFECT_SLOT_COUNT; ++i) aero_audio_stop_effect(rdram, i);
}

void aero_stop_all_effects(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    aero_audio_stop_all_effects(rdram);
}

static void select_effect_instrument(uint8_t* rdram) {
    GLOBAL_W(EFFECT_SOUND_BANK) = MEM_W(BANK_FILE_BANKS, GLOBAL_W(EFFECT_BANK));
    GLOBAL_W(EFFECT_INSTRUMENT) = MEM_W(BANK_INSTRUMENTS, GLOBAL_W(EFFECT_SOUND_BANK));
    GLOBAL_W(SELECTED_SOUND) = MEM_W(INSTRUMENT_SOUNDS, GLOBAL_W(EFFECT_INSTRUMENT));
}

void aero_init_effect_slots(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x70, CONFIG = 0x60 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr config = ADD32(ctx->r29, CONFIG);
    MEM_W(SNDPLAYER_CONFIG_MAXIMUM_SOUNDS, config) = EFFECT_SLOT_COUNT;
    MEM_W(SNDPLAYER_CONFIG_MAXIMUM_EVENTS, config) = UPDATE_COUNT;
    MEM_W(SNDPLAYER_CONFIG_HEAP, config) = (int32_t)AUDIO_HEAP;
    select_effect_instrument(rdram);
    const gpr player = aero_audio_allocate(rdram, ctx, AUDIO_HEAP, 1, SNDPLAYER_SIZE);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_create_sound_player), player, config, 0, 0);
    for (uint32_t i = 0; i < EFFECT_SLOT_COUNT; ++i) {
        const gpr slot = aero_effect_slot(i);
        MEM_W(EFFECT_PLAYER, slot) = (int32_t)player;
        MEM_B(EFFECT_SOUND, slot) = 0;
        MEM_H(EFFECT_ID, slot) = (int16_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_allocate_sound), player,
                                                            GLOBAL_W(SELECTED_SOUND), 0, 0);
        MEM_W(EFFECT_STATE, slot) = CHANGE_NONE;
        const int16_t volume = i < ENGINE_SLOT_COUNT ? DEFAULT_ENGINE_VOLUME : DEFAULT_VOLUME;
        MEM_H(EFFECT_VOLUMES + i * HALF_BYTES, SOUND_SETTINGS) = volume;
        aero_guest_store_f32(rdram, slot, EFFECT_PITCH, 1.0f);
        MEM_B(EFFECT_PAN, slot) = PAN_CENTER;
        MEM_B(EFFECT_MIX, slot) = 0;
        MEM_B(EFFECT_FIELD_10, slot) = DEFAULT_PRIORITY;
        MEM_H(EFFECT_VOLUME, slot) = volume;
    }
    ctx->r29 = caller_stack;
}

static void start_effect(uint8_t* rdram, recomp_context* ctx, gpr slot, gpr player) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_release_sound), player, MEM_H(EFFECT_ID, slot), 0, 0);
    const gpr sound =
        MEM_W(INSTRUMENT_SOUNDS + MEM_BU(EFFECT_SOUND, slot) * POINTER_BYTES, GLOBAL_W(EFFECT_INSTRUMENT));
    GLOBAL_W(SELECTED_SOUND) = (int32_t)sound;
    MEM_H(EFFECT_ID, slot) =
        (int16_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_allocate_sound), player, sound, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_select_sound), player, MEM_H(EFFECT_ID, slot), 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_play_target_sound), player, 0, 0, 0);
}

static void change_effect(uint8_t* rdram, recomp_context* ctx, gpr slot, gpr player) {
    switch (MEM_W(EFFECT_STATE, slot)) {
        case CHANGE_STOP:
            aero_guest_call(rdram, ctx, AERO_ENTRY(aero_stop_target_sound), player, 0, 0, 0);
            MEM_W(EFFECT_STATE, slot) = CHANGE_NONE;
            break;
        case CHANGE_PLAY:
            if ((int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_target_sound_state), player, 0, 0, 0) ==
                PLAYBACK_PLAYING) {
                aero_guest_call(rdram, ctx, AERO_ENTRY(aero_stop_target_sound), player, 0, 0, 0);
            }
            MEM_W(EFFECT_STATE, slot) = CHANGE_WAIT_FOR_STOP;
            break;
        case CHANGE_WAIT_FOR_STOP:
            if ((int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_target_sound_state), player, 0, 0, 0) !=
                PLAYBACK_STOPPED)
                break;
            start_effect(rdram, ctx, slot, player);
            MEM_W(EFFECT_STATE, slot) = CHANGE_NONE;
            break;
        default:
            break;
    }
}

static void update_effects(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    for (uint32_t i = 0; i < EFFECT_SLOT_COUNT; ++i) {
        const gpr slot = aero_effect_slot(i);
        const gpr player = MEM_W(EFFECT_PLAYER, slot);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_select_sound), player, MEM_H(EFFECT_ID, slot), 0, 0);
        const int32_t volume = aero_effect_bus_volume(i, MEM_BU(EFFECT_SOUND, slot), MEM_H(EFFECT_VOLUME, slot));
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_sound_volume), player, volume, 0, 0);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_sound_pan), player, MEM_BU(EFFECT_PAN, slot), 0, 0);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_sound_effect), player, MEM_BU(EFFECT_MIX, slot), 0, 0);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_sound_pitch), player, MEM_W(EFFECT_PITCH, slot), 0, 0);
        change_effect(rdram, ctx, slot, player);
    }
    ctx->r29 = caller_stack;
}

void aero_update_effects(uint8_t* rdram, recomp_context* ctx) {
    update_effects(rdram, ctx);
}

void aero_update_audio_players(uint8_t* rdram, recomp_context* ctx) {
    update_effects(rdram, ctx);
    update_sequences(rdram, ctx);
}

void aero_audio_reset_effects(uint8_t* rdram) {
    for (uint32_t i = 0; i < EFFECT_SLOT_COUNT; ++i) {
        const gpr slot = aero_effect_slot(i);
        MEM_H(EFFECT_VOLUME, slot) = i < ENGINE_SLOT_COUNT ? ENGINE_VOLUME : FULL_VOLUME;
        aero_guest_store_f32(rdram, slot, EFFECT_PITCH, 1.0f);
        MEM_B(EFFECT_PAN, slot) = PAN_CENTER;
        MEM_B(EFFECT_MIX, slot) = 0;
    }
}

void aero_reset_effects(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    aero_audio_reset_effects(rdram);
}

static void begin_sequence_fade(uint8_t* rdram, gpr slot, float seconds, int fade_in, int32_t volume) {
    const int32_t steps = aero_float_to_integer(seconds * (float)FRAMES_PER_SECOND);
    const int32_t current = MEM_H(SEQUENCE_VOLUME, slot);
    const int32_t change = steps != 0 ? current / steps : current;
    GLOBAL_W(FADE_LENGTH) = steps;
    GLOBAL_W(FADE_STEP) = fade_in ? change : -change;
    MEM_H(SEQUENCE_VOLUME, slot) = (int16_t)(fade_in ? 0 : volume);
}

void aero_fade_sequence(uint8_t* rdram, recomp_context* ctx) {
    const int fade_in = (uint8_t)ctx->r5 != 0;
    const uint32_t index = (uint8_t)ctx->r6;
    const int16_t volume = (int16_t)ctx->r7;
    const gpr slot = aero_sequence_slot(index);
    const int32_t frame = GLOBAL_W(FADE_FRAME);
    if (frame != 0 && frame == GLOBAL_W(FADE_LENGTH)) {
        if (!fade_in) aero_audio_stop_sequence(rdram, index);
        MEM_H(SEQUENCE_VOLUME, slot) = volume;
        GLOBAL_W(FADE_FRAME) = 0;
        ctx->r2 = 1;
        return;
    }
    if (frame == 0) begin_sequence_fade(rdram, slot, ctx->f12.fl, fade_in, volume);
    else MEM_H(SEQUENCE_VOLUME, slot) = (int16_t)(MEM_H(SEQUENCE_VOLUME, slot) + GLOBAL_W(FADE_STEP));
    GLOBAL_W(FADE_FRAME) = (int32_t)((uint32_t)frame + 1);
    ctx->r2 = 0;
}

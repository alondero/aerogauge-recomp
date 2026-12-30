#ifndef AERO_AUDIO_LIBRARY_H
#define AERO_AUDIO_LIBRARY_H

#include "aero_guest_math.h"

enum {
    OUTPUT_STEREO = 0,
    OUTPUT_MONO = 1,
    SOUND_OUTPUT_MODE = 0x00,
    MUSIC_VOLUME = 0x02,
    EFFECT_VOLUMES = 0x04,

    HALF_BYTES = 2,

    EFFECT_SLOT_COUNT = 7,
    EFFECT_SLOT_SIZE = 0x18,
    EFFECT_PLAYER = 0x00,
    EFFECT_SOUND = 0x04,
    EFFECT_ID = 0x06,
    EFFECT_STATE = 0x08,
    EFFECT_VOLUME = 0x0C,
    EFFECT_PAN = 0x0E,
    EFFECT_MIX = 0x0F,
    EFFECT_FIELD_10 = 0x10,
    EFFECT_PITCH = 0x14,

    SEQUENCE_SLOT_COUNT = 1,
    SEQUENCE_SLOT_SIZE = 0x20,
    SEQUENCE_NUMBER = 0x00,
    SEQUENCE_STATE = 0x04,
    SEQUENCE_PLAYER = 0x08,
    SEQUENCE_OBJECT = 0x0C,
    SEQUENCE_DATA = 0x10,
    SEQUENCE_VOLUME = 0x14,
    SEQUENCE_PAN = 0x16,
    SEQUENCE_MIX = 0x17,
    SEQUENCE_FIELD_18 = 0x18,
    SEQUENCE_DMA_MESSAGE = 0x1C,

    AUDIO_SETTINGS_OUTPUT_RATE = 0x00,
    AUDIO_SETTINGS_FRAMES_PER_FIELD = 0x04,
    AUDIO_SETTINGS_COMMAND_CAPACITY = 0x08,

    PAN_LEFT = 0x20,
    PAN_CENTER = 0x40,
    PAN_RIGHT = 0x60,
};

static inline gpr aero_effect_slot(uint32_t slot) {
    return ADD32(EFFECT_SLOTS, slot * EFFECT_SLOT_SIZE);
}

static inline gpr aero_sequence_slot(uint32_t slot) {
    return ADD32(SEQUENCE_SLOTS, slot * SEQUENCE_SLOT_SIZE);
}

static inline int32_t aero_effect_volume(uint8_t* rdram, uint32_t slot) {
    return MEM_HU(EFFECT_VOLUMES + slot * HALF_BYTES, SOUND_SETTINGS);
}

void aero_audio_play_sequence(uint8_t* rdram, uint32_t sequence, uint32_t slot);
void aero_audio_stop_sequence(uint8_t* rdram, uint32_t slot);
void aero_audio_play_effect(uint8_t* rdram, uint32_t sound, uint32_t slot);
void aero_audio_stop_effect(uint8_t* rdram, uint32_t slot);
void aero_audio_stop_all_effects(uint8_t* rdram);
void aero_audio_reset_effects(uint8_t* rdram);
void aero_start_audio_manager(uint8_t* rdram, recomp_context* ctx, gpr synthesizer, gpr priority, gpr settings);
void aero_init_sequence_player(uint8_t* rdram, recomp_context* ctx, gpr player, gpr config);

#endif

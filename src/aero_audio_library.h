#ifndef AERO_AUDIO_LIBRARY_H
#define AERO_AUDIO_LIBRARY_H

#include "aero_guest_math.h"

#define AL_AUDIO_FRAME           AERO_ADDR(0x80068138u, 0x80068BC8u)
#define AL_BANK_FILE_NEW         AERO_ADDR(0x80065CA4u, 0x80066734u)
#define AL_CENTS_TO_RATIO        AERO_ADDR(0x80066D00u, 0x80067790u)
#define AL_CLOSE                 AERO_ADDR(0x80067B44u, 0x800685D4u)
#define AL_HEAP_ALLOCATE         AERO_ADDR(0x80065B40u, 0x800665D0u)
#define AL_HEAP_INIT             AERO_ADDR(0x80065B00u, 0x80066590u)
#define AL_INIT                  AERO_ADDR(0x80067B7Cu, 0x8006860Cu)
#define AL_LINK                  AERO_ADDR(0x80067B20u, 0x800685B0u)
#define AL_UNLINK                AERO_ADDR(0x80067AF0u, 0x80068580u)
#define AL_SEQUENCE_FILE_NEW     AERO_ADDR(0x80065DA8u, 0x80066838u)
#define AL_SEQUENCE_NEW          AERO_ADDR(0x8006672Cu, 0x800671BCu)
#define AL_SEQUENCE_NEXT_EVENT   AERO_ADDR(0x80066434u, 0x80066EC4u)
#define AL_SEQUENCE_NEXT_DELTA   AERO_ADDR(0x80066B1Cu, 0x800675ACu)
#define AL_PLAYER_DELETE         AERO_ADDR(0x80067E50u, 0x800688E0u)
#define AL_PLAYER_PLAY           AERO_ADDR(0x80066CD0u, 0x80067760u)
#define AL_PLAYER_SET_BANK       AERO_ADDR(0x80065DF0u, 0x80066880u)
#define AL_PLAYER_SET_SEQUENCE   AERO_ADDR(0x80066C90u, 0x80067720u)
#define AL_PLAYER_SET_VOLUME     AERO_ADDR(0x80066020u, 0x80066AB0u)
#define AL_PLAYER_STOP           AERO_ADDR(0x80066060u, 0x80066AF0u)
#define AL_SOUNDS_ALLOCATE       AERO_ADDR(0x80067620u, 0x800680B0u)
#define AL_SOUNDS_DEALLOCATE     AERO_ADDR(0x800678D0u, 0x80068360u)
#define AL_SOUNDS_DELETE         AERO_ADDR(0x80067E80u, 0x80068910u)
#define AL_SOUNDS_GET_STATE      AERO_ADDR(0x800678B0u, 0x80068340u)
#define AL_SOUNDS_NEW            AERO_ADDR(0x800674E4u, 0x80067F74u)
#define AL_SOUNDS_PLAY           AERO_ADDR(0x80067920u, 0x800683B0u)
#define AL_SOUNDS_SET_EFFECT_MIX AERO_ADDR(0x800677A0u, 0x80068230u)
#define AL_SOUNDS_SET_PAN        AERO_ADDR(0x80067740u, 0x800681D0u)
#define AL_SOUNDS_SET_PITCH      AERO_ADDR(0x80067800u, 0x80068290u)
#define AL_SOUNDS_SET_SOUND      AERO_ADDR(0x800676C0u, 0x80068150u)
#define AL_SOUNDS_SET_VOLUME     AERO_ADDR(0x800676E0u, 0x80068170u)
#define AL_SOUNDS_STOP           AERO_ADDR(0x80067860u, 0x800682F0u)
#define COPY_FROM_ROM            AERO_ADDR(0x80065690u, 0x80066150u)

#define AUDIO_OUTPUT_MODE        AERO_GUEST(0x8019E4A0u, 0x8019B4A0u)
#define AUDIO_HEAP               AERO_GUEST(0x80109B88u, 0x80106C78u)
#define EFFECT_SLOTS             AERO_GUEST(0x80109C28u, 0x80106D18u)
#define SEQUENCE_SLOTS           AERO_GUEST(0x80109BC8u, 0x80106CB8u)
#define SEQUENCE_DMA_QUEUE       AERO_GUEST(0x80109BE8u, 0x80106CD8u)

enum {
    OUTPUT_STEREO = 0,
    OUTPUT_MONO = 1,
    MUSIC_VOLUME = 0x02,
    EFFECT_VOLUMES = 0x04,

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

    PAN_LEFT = 0x20,
    PAN_CENTER = 0x40,
    PAN_RIGHT = 0x60,
};

static inline float aero_unsigned_to_float(uint32_t value) {
    const float converted = (float)(int32_t)value;
    return (int32_t)value < 0 ? converted + 4294967296.0f : converted;
}

static inline gpr aero_effect_slot(uint32_t slot) {
    return ADD32(EFFECT_SLOTS, slot * EFFECT_SLOT_SIZE);
}

static inline gpr aero_sequence_slot(uint32_t slot) {
    return ADD32(SEQUENCE_SLOTS, slot * SEQUENCE_SLOT_SIZE);
}

static inline int32_t aero_effect_volume(uint8_t* rdram, uint32_t slot) {
    return MEM_HU(EFFECT_VOLUMES + slot * 2, AUDIO_OUTPUT_MODE);
}

static inline gpr aero_audio_allocate(uint8_t* rdram, recomp_context* ctx, gpr heap, gpr count, int32_t size) {
    MEM_W(0x10, ctx->r29) = size;
    return aero_guest_result(rdram, ctx, AL_HEAP_ALLOCATE, 0, 0, heap, count);
}

static inline float aero_cents_to_ratio(uint8_t* rdram, recomp_context* ctx, int32_t cents) {
    aero_guest_call(rdram, ctx, AL_CENTS_TO_RATIO, (gpr)cents, 0, 0, 0);
    return ctx->f0.fl;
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

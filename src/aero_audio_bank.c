#include "aero_guest_sdk.h"

#define POST_AUDIO_EVENT AERO_ADDR(0x8006A27Cu, 0x8006AD0Cu)

enum {
    HEAP_BASE = 0x00,
    HEAP_CURRENT = 0x04,
    HEAP_LENGTH = 0x08,
    HEAP_COUNT = 0x0C,
    HEAP_ALIGNMENT = 16,

    BANK_FILE_MAGIC = 0x4231,
    FILE_MAGIC = 0x00,
    FILE_COUNT = 0x02,
    FILE_ENTRIES = 0x04,
    SEQUENCE_ENTRY_SIZE = 8,

    BANK_INSTRUMENT_COUNT = 0x00,
    BANK_RELOCATED = 0x02,
    BANK_PERCUSSION = 0x08,
    BANK_INSTRUMENTS = 0x0C,

    INSTRUMENT_RELOCATED = 0x03,
    INSTRUMENT_SOUND_COUNT = 0x0E,
    INSTRUMENT_SOUNDS = 0x10,

    SOUND_ENVELOPE = 0x00,
    SOUND_KEY_MAP = 0x04,
    SOUND_WAVE = 0x08,
    SOUND_RELOCATED = 0x0E,

    WAVE_BASE = 0x00,
    WAVE_TYPE = 0x08,
    WAVE_RELOCATED = 0x09,
    WAVE_LOOP = 0x0C,
    WAVE_BOOK = 0x10,
    WAVE_ADPCM = 0,
    WAVE_RAW = 1,

    SEQUENCER_EVENTS = 0x48,
    EVENT_SET_BANK = 14,
};

void aero_init_audio_heap(uint8_t* rdram, recomp_context* ctx) {
    const gpr heap = ctx->r4;
    const uint32_t misaligned = (uint32_t)ctx->r5 % HEAP_ALIGNMENT;
    const gpr base = misaligned != 0 ? ADD32(ctx->r5, HEAP_ALIGNMENT - misaligned) : ctx->r5;
    MEM_W(HEAP_BASE, heap) = (int32_t)base;
    MEM_W(HEAP_LENGTH, heap) = (int32_t)ctx->r6;
    MEM_W(HEAP_COUNT, heap) = 0;
    MEM_W(HEAP_CURRENT, heap) = (int32_t)base;
}

void aero_allocate_audio(uint8_t* rdram, recomp_context* ctx) {
    const gpr heap = ctx->r6;
    const uint32_t bytes = (uint32_t)ctx->r7 * (uint32_t)MEM_W(0x10, ctx->r29);
    const uint32_t size = (bytes + HEAP_ALIGNMENT - 1) & ~(uint32_t)(HEAP_ALIGNMENT - 1);
    const uint32_t end = (uint32_t)MEM_W(HEAP_BASE, heap) + (uint32_t)MEM_W(HEAP_LENGTH, heap);
    const uint32_t current = (uint32_t)MEM_W(HEAP_CURRENT, heap);
    ctx->r2 = 0;
    if (end < current + size) return;
    MEM_W(HEAP_CURRENT, heap) = (int32_t)(current + size);
    ctx->r2 = (gpr)(int32_t)current;
}

static gpr relocate(uint8_t* rdram, gpr record, int32_t offset, gpr base) {
    const gpr address = ADD32(MEM_W(offset, record), base);
    MEM_W(offset, record) = (int32_t)address;
    return address;
}

static void relocate_present(uint8_t* rdram, gpr record, int32_t offset, gpr base) {
    if (MEM_W(offset, record) != 0) relocate(rdram, record, offset, base);
}

static void relocate_sound(uint8_t* rdram, gpr sound, gpr bank_base, gpr wave_base) {
    if (MEM_BU(SOUND_RELOCATED, sound) != 0) return;
    MEM_B(SOUND_RELOCATED, sound) = 1;
    relocate(rdram, sound, SOUND_ENVELOPE, bank_base);
    relocate(rdram, sound, SOUND_KEY_MAP, bank_base);
    const gpr wave = relocate(rdram, sound, SOUND_WAVE, bank_base);
    if (MEM_BU(WAVE_RELOCATED, wave) != 0) return;
    MEM_B(WAVE_RELOCATED, wave) = 1;
    relocate(rdram, wave, WAVE_BASE, wave_base);
    if (MEM_BU(WAVE_TYPE, wave) == WAVE_ADPCM) {
        relocate(rdram, wave, WAVE_BOOK, bank_base);
        relocate_present(rdram, wave, WAVE_LOOP, bank_base);
    } else if (MEM_BU(WAVE_TYPE, wave) == WAVE_RAW) {
        relocate_present(rdram, wave, WAVE_LOOP, bank_base);
    }
}

static void relocate_instrument(uint8_t* rdram, gpr instrument, gpr bank_base, gpr wave_base) {
    if (MEM_BU(INSTRUMENT_RELOCATED, instrument) != 0) return;
    MEM_B(INSTRUMENT_RELOCATED, instrument) = 1;
    for (int32_t i = 0; i < MEM_H(INSTRUMENT_SOUND_COUNT, instrument); ++i) {
        relocate_sound(rdram, relocate(rdram, instrument, INSTRUMENT_SOUNDS + i * 4, bank_base), bank_base, wave_base);
    }
}

static void relocate_bank(uint8_t* rdram, gpr bank, gpr bank_base, gpr wave_base) {
    if (MEM_BU(BANK_RELOCATED, bank) != 0) return;
    MEM_B(BANK_RELOCATED, bank) = 1;
    if (MEM_W(BANK_PERCUSSION, bank) != 0) {
        relocate_instrument(rdram, relocate(rdram, bank, BANK_PERCUSSION, bank_base), bank_base, wave_base);
    }
    for (int32_t i = 0; i < MEM_H(BANK_INSTRUMENT_COUNT, bank); ++i) {
        const gpr instrument = relocate(rdram, bank, BANK_INSTRUMENTS + i * 4, bank_base);
        if (instrument != 0) relocate_instrument(rdram, instrument, bank_base, wave_base);
    }
}

void aero_relocate_instrument(uint8_t* rdram, recomp_context* ctx) {
    relocate_instrument(rdram, ctx->r4, ctx->r5, ctx->r7);
}

void aero_relocate_bank_file(uint8_t* rdram, recomp_context* ctx) {
    const gpr file = ctx->r4;
    if (MEM_H(FILE_MAGIC, file) != BANK_FILE_MAGIC) return;
    for (int32_t i = 0; i < MEM_H(FILE_COUNT, file); ++i) {
        const gpr bank = relocate(rdram, file, FILE_ENTRIES + i * 4, file);
        if (bank != 0) relocate_bank(rdram, bank, file, ctx->r5);
    }
}

void aero_relocate_sequence_file(uint8_t* rdram, recomp_context* ctx) {
    const gpr file = ctx->r4;
    for (int32_t i = 0; i < MEM_H(FILE_COUNT, file); ++i) {
        relocate(rdram, file, FILE_ENTRIES + i * SEQUENCE_ENTRY_SIZE, ctx->r5);
    }
}

void aero_set_sequencer_bank(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28, EVENT = 0x18 };
    const gpr events = ADD32(ctx->r4, SEQUENCER_EVENTS);
    const gpr bank = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr event = ADD32(ctx->r29, EVENT);
    MEM_H(0, event) = EVENT_SET_BANK;
    MEM_W(4, event) = (int32_t)bank;
    aero_guest_call(rdram, ctx, POST_AUDIO_EVENT, events, event, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_audio_heap_hook_1(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }
void aero_audio_heap_hook_2(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }

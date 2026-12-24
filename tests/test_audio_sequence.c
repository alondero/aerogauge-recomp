#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recomp.h"

#undef NDEBUG
#include <assert.h>

extern void aero_open_sequence(uint8_t* rdram, recomp_context* ctx);

recomp_func_t* get_function(int32_t vram) {
    (void)vram;
    return NULL;
}

enum {
    RAM_SIZE = 0x800000,
    SEQ = 0x800F7A90u,
    SEQUENCE_FILE = 0x800F7B90u,
    TRACK_INDEX = 5u,
    TRACK_OFFSET = 0x48u,
    DIVISION = 48u,
    TRACK_DELTA = 0x7Fu,
    SEQ_FILE = 0x00,
    SEQ_TRACKS = 0x04,
    SEQ_BEATS_PER_TICK = 0x08,
    SEQ_CURSOR = 0x18,
    SEQ_TRACK_DELTA = 0xB8,
};

static uint32_t offset(uint32_t address) { return address - 0x80000000u; }
static uint32_t load32(uint8_t* memory, uint32_t address) { return *(uint32_t*)(memory + offset(address)); }
static void store32(uint8_t* memory, uint32_t address, uint32_t value) {
    *(uint32_t*)(memory + offset(address)) = value;
}
static void store8(uint8_t* memory, uint32_t address, uint8_t value) {
    memory[offset(address) ^ 3u] = value;
}

int main(void) {
    uint8_t* memory = (uint8_t*)calloc(1, RAM_SIZE);
    assert(memory != NULL);
    store32(memory, SEQUENCE_FILE + TRACK_INDEX * 4u, TRACK_OFFSET);
    store32(memory, SEQUENCE_FILE + 0x40u, DIVISION);
    store8(memory, SEQUENCE_FILE + TRACK_OFFSET, (uint8_t)TRACK_DELTA);
    recomp_context ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.r4 = (gpr)(int32_t)SEQ;
    ctx.r5 = (gpr)(int32_t)SEQUENCE_FILE;
    aero_open_sequence(memory, &ctx);
    assert(load32(memory, SEQ + SEQ_FILE) == SEQUENCE_FILE);
    assert(load32(memory, SEQ + SEQ_TRACKS) == 1u << TRACK_INDEX);
    assert(load32(memory, SEQ + SEQ_CURSOR) == 0);
    assert(load32(memory, SEQ + SEQ_CURSOR + TRACK_INDEX * 4u) == SEQUENCE_FILE + TRACK_OFFSET + 1u);
    assert(load32(memory, SEQ + SEQ_TRACK_DELTA) == 0);
    assert(load32(memory, SEQ + SEQ_TRACK_DELTA + TRACK_INDEX * 4u) == TRACK_DELTA);
    const float beats = 1.0f / (float)DIVISION;
    uint32_t beat_bits;
    memcpy(&beat_bits, &beats, sizeof(beat_bits));
    assert(load32(memory, SEQ + SEQ_BEATS_PER_TICK) == beat_bits);
    free(memory);
    puts("audio_sequence_open: OK");
    return 0;
}

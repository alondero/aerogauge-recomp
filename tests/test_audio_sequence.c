#include <stdio.h>
#include <sys/mman.h>

#include "recomp.h"

#undef NDEBUG
#include <assert.h>

enum {
    SEQUENCE_ADDRESS = 0x110000, FILE_ADDRESS = 0x120000,
    SEQ_TRACKS = 0x04, SEQ_BEATS_PER_TICK = 0x08, SEQ_CURSOR = 0x18, SEQ_TRACK_DELTA = 0xB8,
    FILE_DIVISION = 0x40, FIRST_TRACK_DATA = 0x44, LAST_TRACK_DATA = 0x48, TRACK_COUNT = 16,
};

void aero_open_sequence(uint8_t* rdram, recomp_context* ctx);

recomp_func_t* get_function(int32_t address) {
    (void)address;
    assert(!"opening a sequence calls no guest function");
    return NULL;
}

static uint8_t* reserve_rdram(void) {
    const size_t reservation = (size_t)8 << 30, usable = (size_t)8 << 20;
    void* memory = mmap(NULL, reservation, PROT_NONE, MAP_ANONYMOUS | MAP_PRIVATE | MAP_NORESERVE, -1, 0);
    assert(memory != MAP_FAILED);
    assert(mprotect(memory, usable, PROT_READ | PROT_WRITE) == 0);
    return memory;
}

int main(void) {
    uint8_t* rdram = reserve_rdram();
    const gpr sequence = (gpr)(int32_t)(0x80000000u + SEQUENCE_ADDRESS);
    const gpr file = (gpr)(int32_t)(0x80000000u + FILE_ADDRESS);
    MEM_W(0, file) = FIRST_TRACK_DATA;
    MEM_W((TRACK_COUNT - 1) * 4, file) = LAST_TRACK_DATA;
    MEM_W(FILE_DIVISION, file) = 480;
    MEM_B(FIRST_TRACK_DATA, file) = 0x10;
    MEM_B(LAST_TRACK_DATA, file) = (int8_t)0x81;
    MEM_B(LAST_TRACK_DATA + 1, file) = 0x02;

    recomp_context ctx = {0};
    ctx.r4 = sequence;
    ctx.r5 = file;
    aero_open_sequence(rdram, &ctx);

    assert((uint32_t)MEM_W(0, sequence) == (uint32_t)file);
    assert(MEM_W(SEQ_TRACKS, sequence) == 0x8001);
    assert((uint32_t)MEM_W(SEQ_CURSOR, sequence) == (uint32_t)file + FIRST_TRACK_DATA + 1);
    assert(MEM_W(SEQ_CURSOR + 4, sequence) == 0);
    assert((uint32_t)MEM_W(SEQ_CURSOR + (TRACK_COUNT - 1) * 4, sequence) == (uint32_t)file + LAST_TRACK_DATA + 2);
    assert(MEM_W(SEQ_TRACK_DELTA, sequence) == 0x10);
    assert(MEM_W(SEQ_TRACK_DELTA + (TRACK_COUNT - 1) * 4, sequence) == 0x82);
    assert(MEM_W(SEQ_BEATS_PER_TICK, sequence) == 0x3B088889);
    puts("audio_sequence_open: ok");
    return 0;
}

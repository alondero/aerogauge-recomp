#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#include "recomp.h"

#undef NDEBUG
#include <assert.h>

enum {
    STACK = 0x100000, FILTER = 0x110000, WAVE = 0x120000, OUTPUT = 0x130000, LIST = 0x140000,
    DECODER_STATE = 0x14, DECODER_LOOP_STATE = 0x18, DECODER_WAVE = 0x28, DECODER_BOOK_BYTES = 0x2C,
    DECODER_LAST_SAMPLE = 0x3C, DECODER_FIRST = 0x40,
    WAVE_BOOK = 0x10, BOOK_ENTRIES = 8, STACK_LIST = 0x10,
    STATE_ADDRESS = 0x00150000, LOOP_STATE_ADDRESS = 0x00160000, BOOK_ADDRESS = 0x00170000,
    OTHER_BOOK_ADDRESS = 0x00180000, BOOK_BYTES = 0x20,
    INPUT = 0x240, OUTPUT_BUFFER = 0x340, SAMPLES = 16, DECODE_FLAGS = 3,
    LOAD_CODEBOOK = 0x0B000000, SET_LOOP = 0x0F000000, SET_BUFFER = 0x08000000, DECODE = 0x01000000,
};

void aero_decode_frames(uint8_t* rdram, recomp_context* ctx);
void aero_render_decoder(uint8_t* rdram, recomp_context* ctx);

static uint8_t* rdram;

recomp_func_t* get_function(int32_t address) {
    (void)address;
    assert(!"these cases load no input");
    return NULL;
}

static gpr guest(uint32_t offset) { return (gpr)(int32_t)(0x80000000u + offset); }
static uint32_t word(gpr address) { return (uint32_t)MEM_W(0, address); }

static void reset(void) {
    memset(rdram, 0, 0x200000);
    MEM_W(DECODER_STATE, guest(FILTER)) = (int32_t)guest(STATE_ADDRESS);
    MEM_W(DECODER_LOOP_STATE, guest(FILTER)) = (int32_t)guest(LOOP_STATE_ADDRESS);
    MEM_W(DECODER_WAVE, guest(FILTER)) = (int32_t)guest(WAVE);
    MEM_W(DECODER_BOOK_BYTES, guest(FILTER)) = BOOK_BYTES;
    MEM_W(DECODER_LAST_SAMPLE, guest(FILTER)) = 8;
    MEM_W(DECODER_FIRST, guest(FILTER)) = 1;
    MEM_W(WAVE_BOOK, guest(WAVE)) = (int32_t)guest(BOOK_ADDRESS);
}

static gpr decode_frames(gpr list, uint32_t flags) {
    recomp_context ctx = {0};
    ctx.r16 = list;
    ctx.r18 = guest(FILTER);
    ctx.r19 = INPUT;
    ctx.r20 = flags;
    ctx.r21 = OUTPUT_BUFFER;
    ctx.r22 = SAMPLES;
    ctx.r29 = guest(STACK);
    aero_decode_frames(rdram, &ctx);
    assert(ctx.r29 == guest(STACK));
    return ctx.r2;
}

static void render_decoder(gpr list) {
    recomp_context ctx = {0};
    ctx.r4 = guest(FILTER);
    ctx.r5 = guest(OUTPUT);
    ctx.r6 = 8;
    ctx.r29 = guest(STACK);
    MEM_W(STACK_LIST, ctx.r29) = (int32_t)list;
    aero_render_decoder(rdram, &ctx);
    assert(ctx.r29 == guest(STACK));
}

static void test_separate_list(void) {
    reset();
    const gpr list = guest(LIST);
    assert(decode_frames(list, DECODE_FLAGS) == list + 24);
    assert(word(list) == SET_LOOP);
    assert(word(list + 4) == LOOP_STATE_ADDRESS);
    assert(word(list + 8) == (SET_BUFFER | INPUT));
    assert(word(list + 12) == (OUTPUT_BUFFER << 16 | SAMPLES * 2));
    assert(word(list + 16) == (DECODE | DECODE_FLAGS << 16));
    assert(word(list + 20) == STATE_ADDRESS);
    assert(word(guest(FILTER) + DECODER_FIRST) == 0);

    reset();
    render_decoder(list);
    assert(word(list) == (LOAD_CODEBOOK | BOOK_BYTES));
    assert(word(list + 4) == BOOK_ADDRESS + BOOK_ENTRIES);
}

static void test_loop_state_overlap(void) {
    reset();
    const gpr list = guest(FILTER + DECODER_LOOP_STATE);
    decode_frames(list, DECODE_FLAGS);
    assert(word(list) == SET_LOOP);
    assert(word(list + 4) == SET_LOOP);
}

static void test_decoder_state_overlap(void) {
    reset();
    const gpr list = guest(FILTER + DECODER_STATE - 8);
    decode_frames(list, 1);
    assert(word(list + 8) == (DECODE | 1 << 16));
    assert(word(list + 12) == (DECODE | 1 << 16));
}

static void test_book_overlap(void) {
    reset();
    const gpr list = guest(WAVE + WAVE_BOOK);
    render_decoder(list);
    assert(word(list) == (LOAD_CODEBOOK | BOOK_BYTES));
    assert(word(list + 4) == (LOAD_CODEBOOK | BOOK_BYTES) + BOOK_ENTRIES);
}

static void test_wave_overlap(void) {
    reset();
    const gpr list = guest(FILTER + DECODER_WAVE);
    MEM_W(WAVE_BOOK, (gpr)(LOAD_CODEBOOK | BOOK_BYTES)) = (int32_t)guest(OTHER_BOOK_ADDRESS);
    render_decoder(list);
    assert(word(list) == (LOAD_CODEBOOK | BOOK_BYTES));
    assert(word(list + 4) == OTHER_BOOK_ADDRESS + BOOK_ENTRIES);
}

int main(int argc, char** argv) {
    const size_t reservation = (size_t)4 << 30, wave_page = (size_t)0x80000000u + LOAD_CODEBOOK;
    void* memory = mmap(NULL, reservation, PROT_NONE, MAP_ANONYMOUS | MAP_PRIVATE | MAP_NORESERVE, -1, 0);
    assert(memory != MAP_FAILED);
    rdram = memory;
    assert(mprotect(rdram, 0x200000, PROT_READ | PROT_WRITE) == 0);
    assert(mprotect(rdram + wave_page, 0x10000, PROT_READ | PROT_WRITE) == 0);

    static const struct { const char* name; void (*run)(void); } k_cases[] = {
        {"separate_list", test_separate_list}, {"loop_state_overlap", test_loop_state_overlap},
        {"decoder_state_overlap", test_decoder_state_overlap}, {"book_overlap", test_book_overlap},
        {"wave_overlap", test_wave_overlap}};
    unsigned ran = 0;
    for (unsigned i = 0; i < sizeof(k_cases) / sizeof(k_cases[0]); ++i) {
        if (argc > 1 && strcmp(argv[1], k_cases[i].name) != 0) continue;
        k_cases[i].run();
        printf("%s: ok\n", k_cases[i].name);
        ++ran;
    }
    assert(ran != 0);
    return 0;
}

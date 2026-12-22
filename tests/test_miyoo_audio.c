#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#ifdef REFERENCE
void run_list(const uint32_t *commands, int count);
#else
#include "../miyoo/hh/audio/hh_aspclassic.c"
static void run_list(const uint32_t *commands, int count) {
    resample_ready = 1;
    hh_aspclassic_run(commands, count);
}
#endif

#define RAM 0x80000000u
#define VOICE 0x1000u
#define STATE 0x2000u
#define OUTPUT 0x3000u
#define LIST 0x4000u
#define SAMPLES 160
#define BYTES (SAMPLES * 2)
#define IN 0u
#define BUS 0x140u
#define BUS_BYTES 0x140u

static int length;

static void command(uint32_t high, uint32_t low) {
    uint32_t *list = (uint32_t *)(uintptr_t)(RAM + LIST);
    list[length * 2] = high;
    list[length * 2 + 1] = low;
    length++;
}

static void envelope(uint32_t flags, int volume, int target, uint32_t rate, int dry, int wet, int gain) {
    uint64_t hash = 0xcbf29ce484222325ULL;
    int i;
    length = 0;
    command(0x02000000u | BUS, 4 * BUS_BYTES);
    command(0x08000000u | IN, BYTES);
    command(0x04000000u, VOICE);
    command(0x08000000u | IN, (BUS + 3 * BUS_BYTES) << 16 | BYTES);
    command(0x0C000000u | (uint16_t)gain, IN << 16 | (BUS + BUS_BYTES));
    command(0x08000000u | IN, BUS << 16 | BYTES);
    command(0x08080000u | (BUS + BUS_BYTES), (BUS + 2 * BUS_BYTES) << 16 | (BUS + 3 * BUS_BYTES));
    if (flags & 1) {
        command(0x09060000u | (uint16_t)volume, 0);
        command(0x09040000u | (uint16_t)(volume / 2), 0);
        command(0x09020000u | (uint16_t)target, rate);
        command(0x09000000u | (uint16_t)(target / 2), rate);
        command(0x09080000u | (uint16_t)dry, (uint16_t)wet);
    }
    command(0x03000000u | flags << 16, STATE);
    for (i = 0; i < 4; i++) {
        command(0x08000000u, (BUS + i * BUS_BYTES) << 16 | BYTES);
        command(0x06000000u, OUTPUT + i * BYTES);
    }
    run_list((const uint32_t *)(uintptr_t)(RAM + LIST), length);
    for (i = 0; i < SAMPLES * 4; i++) {
        hash ^= *(uint16_t *)(uintptr_t)((RAM + OUTPUT + 2 * i) ^ 2);
        hash *= 0x100000001b3ULL;
    }
    printf("%016llx\n", (unsigned long long)hash);
}

int main(void) {
    int i;
    uint32_t noise = 1;
    if (mmap((void *)(uintptr_t)RAM, 0x800000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0)
        == MAP_FAILED) return 1;
    for (i = 0; i < SAMPLES; i++) {
        noise = noise * 1103515245u + 12345u;
        *(int16_t *)(uintptr_t)((RAM + VOICE + 2 * i) ^ 2) = (int16_t)(noise >> 16);
    }
    envelope(9, 1000, 30000, 0x00012000u, 0x6000, 0x2000, 0x3000);
    envelope(8, 0, 0, 0, 0, 0, -0x3000);
    envelope(9, 30000, 200, 0x0000E000u, 0x7FFF, 0x4000, 0x7FFF);
    envelope(8, 0, 0, 0, 0, 0, 0);
    envelope(1, 20000, 20000, 0x00010000u, 0x5000, 0x1000, 0x100);
    envelope(9, 32767, 32767, 0x00018000u, 0x7FFF, 0x7FFF, 0x7FFF);
    envelope(0, 0, 0, 0, 0, 0, 0x7FFF);
    return 0;
}

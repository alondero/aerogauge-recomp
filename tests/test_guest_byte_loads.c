#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef uint64_t gpr;

#define KSEG0 0xFFFFFFFF80000000u
#define MEM_BU(offset, reg) (*(uint8_t*)(rdram + ((((reg) + (offset)) ^ 3) - KSEG0)))

enum { MEMORY_SIZE = 64, FIRST_COLOR = 16, SECOND_COLOR = 32 };

#if defined(_MSC_VER)
__declspec(noinline)
#else
__attribute__((noinline))
#endif
static uint32_t load_color(uint8_t* rdram, const volatile int* second) {
    gpr color = *second ? KSEG0 + SECOND_COLOR : KSEG0 + FIRST_COLOR;
    return ((uint32_t)MEM_BU(0, color) << 24) | ((uint32_t)MEM_BU(1, color) << 16) |
           ((uint32_t)MEM_BU(2, color) << 8);
}

int main(void) {
    uint8_t* memory = malloc(MEMORY_SIZE);
    if (!memory) return 1;
    for (int i = 0; i < MEMORY_SIZE; ++i) memory[i ^ 3] = (uint8_t)i;
    for (volatile int second = 0; second < 2; ++second) {
        uint32_t expected = second ? 0x20212200u : 0x10111200u;
        uint32_t color = load_color(memory, &second);
        if (color != expected) {
            fprintf(stderr, "color %d: got %08x, expected %08x\n", second, color, expected);
            return 1;
        }
    }
    free(memory);
    return 0;
}

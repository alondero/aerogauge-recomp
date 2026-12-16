
#include <stdint.h>

#include "recomp.h"
#include "aero_log.h"

static void w8(uint8_t* rdram, uint32_t a, uint8_t v) {
    rdram[((a ^ 3u) - 0x80000000u)] = v;
}
static uint8_t r8(const uint8_t* rdram, uint32_t a) {
    return rdram[((a ^ 3u) - 0x80000000u)];
}

volatile int g_aero_log_file_threshold;
volatile int g_aero_log_console_threshold;

void aero_log_write(AeroLogLevel level, const char* tag, const char* format, ...) {
    (void)level; (void)tag; (void)format;
}

recomp_func_t* get_function(int32_t vram) {
    extern void func_80036C54(uint8_t*, recomp_context*);
    return vram == (int32_t)0x80036C54 ? func_80036C54 : 0;
}

static uint32_t g_last_track;
static uint8_t  g_last_group;
static uint8_t  g_last_track_byte;
static uint8_t  g_loader_called;
static uint8_t  g_loader_skip_called;

void func_80036C54(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    g_loader_called++;
    g_last_group      = r8(rdram, 0x8013FF94u);
    g_last_track_byte = r8(rdram, 0x8013FF9Bu);
    if (g_last_group == 0) {
        g_loader_skip_called++;
    }
}

uint32_t warp_loader_stub_last_track(void)        { return g_last_track; }
uint8_t  warp_loader_stub_last_group(void)        { return g_last_group; }
uint8_t  warp_loader_stub_last_track_byte(void)   { return g_last_track_byte; }
uint8_t  warp_loader_stub_called(void)            { return g_loader_called; }
uint8_t  warp_loader_stub_skipped(void)           { return g_loader_skip_called; }
void     warp_loader_stub_reset(void)             {
    g_last_track = 0; g_last_group = 0; g_last_track_byte = 0;
    g_loader_called = 0; g_loader_skip_called = 0;
}

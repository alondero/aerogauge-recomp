#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recomp.h"

extern void aero_warp_request(int track0, int craft);
extern void aero_warp_tick(uint8_t* rdram, recomp_context* ctx);
extern int aero_warp_applied(void);
extern int aero_warp_track(void);
extern int aero_warp_craft(void);
extern int aero_warp_failed(void);
extern uint32_t warp_loader_stub_last_track(void);
extern uint8_t  warp_loader_stub_last_group(void);
extern uint8_t  warp_loader_stub_last_track_byte(void);
extern uint8_t  warp_loader_stub_called(void);
extern uint8_t  warp_loader_stub_skipped(void);
extern void     warp_loader_stub_reset(void);

static int failures = 0;
#define CHECK(cond, msg)                                                    \
    do {                                                                    \
        if (!(cond)) {                                                      \
            fprintf(stderr, "FAIL: %s (%s)\n", msg, #cond);                 \
            ++failures;                                                     \
        }                                                                   \
    } while (0)

#define RDRAM_SIZE (8u * 1024u * 1024u)
static uint8_t* rdram;

static void  w32(uint32_t a, uint32_t v) { *(uint32_t*)(rdram + (a - 0x80000000u)) = v; }
static uint32_t r32(uint32_t a) { return *(uint32_t*)(rdram + (a - 0x80000000u)); }
static void  w8(uint32_t a, uint8_t v) { rdram[((a ^ 3u) - 0x80000000u)] = v; }
static uint8_t r8(uint32_t a) { return rdram[((a ^ 3u) - 0x80000000u)]; }
static uint16_t r16(uint32_t a) { return *(uint16_t*)(rdram + ((a ^ 2u) - 0x80000000u)); }

static void reset_guest(uint32_t scene) {
    memset(rdram, 0, RDRAM_SIZE);
    w8(0x8013FFAAu, 1);
    w32(0x8013FF80u, scene);
    w32(0x8013FF84u, scene);
    w32(0x8013FF88u, 6);
    w32(0x80081F30u + 8, 0x80080E68u);
}

static void tick_n(int n) {
    recomp_context ctx;
    memset(&ctx, 0, sizeof(ctx));
    for (int i = 0; i < n; i++) aero_warp_tick(rdram, &ctx);
}

int main(void) {
    rdram = (uint8_t*)calloc(RDRAM_SIZE, 1);
#if defined(_WIN32)
    _putenv_s("AERO_WARP", "7:1");
#else
    setenv("AERO_WARP", "7:1", 1);
#endif

    reset_guest(4);
    w8(0x8013FFAAu, 0);
    aero_warp_request(2, -1);
    tick_n(60);
    CHECK(r32(0x8013FF84u) == 4, "holds while block uninitialized");
    CHECK(aero_warp_failed() == 1, "invalid environment warp is published as failed");

    reset_guest(4);
    w32(0x8013FF84u, 5);
    tick_n(60);
    CHECK(r8(0x8013FF90u) == 0, "holds while transition in flight");

    reset_guest(4);
    tick_n(10);
    CHECK(r32(0x8013FF84u) == 4, "holds inside stability window");
    tick_n(40);
    CHECK(r32(0x8013FF84u) == 5, "fires after stability window");
    CHECK(aero_warp_applied() == 1, "warp application is published");
    CHECK(aero_warp_track() == 3, "published warp track is scenario-style one-based");
    CHECK(aero_warp_craft() == 0, "default craft is published as unspecified");

    CHECK(r32(0x8008F290u) == 0, "game mode forged to 0");
    CHECK(r8(0x8013FF90u) == 4, "race-mode byte = 4 (menu race)");
    CHECK(r8(0x8013FF9Cu) == 6, "menu-entry byte = 6");
    CHECK(r8(0x8013FF9Bu) == 2, "track byte = requested track");
    CHECK(r32(0x8008B318u + 20 * 2) == 0x80080E68u, "committed-track pointer copied");
    CHECK(r32(0x8008EE9Cu) == 1, "launch word 0x8008EE9C = 1");
    CHECK(r8(0x8008EF58u) == 1, "launch latch 0x8008EF58 = 1");
    CHECK(r16(0x80109BDCu) == 0, "halfword 0x80109BDC cleared");
    CHECK(r32(0x8013FF44u) == 0, "course table cleared");
    CHECK(r32(0x8013FF88u) == 6, "phase = fresh entry");
    CHECK(r8(0x8013FF95u) == 0, "hotkey default keeps craft byte");
    CHECK(warp_loader_stub_called() == 1, "race-BGM loader invoked exactly once on fire");
    CHECK(warp_loader_stub_last_track_byte() == 2, "loader saw RP_TRACK = requested track (2)");
    CHECK(warp_loader_stub_last_group() == 1, "loader saw RP_GROUP = 1 for track < 4");
    CHECK(warp_loader_stub_skipped() == 0, "loader did not skip (non-zero group → loads)");
    tick_n(60);
    CHECK(r32(0x8013FF84u) == 5, "request consumed (no double fire)");

    reset_guest(5);
    aero_warp_request(0, -1);
    tick_n(40);
    CHECK(r32(0x8013FF8Cu) == 7, "race scene: runner exit sequence triggered");
    CHECK(r32(0x8013FF84u) == 5, "race scene: no direct scene switch");
    reset_guest(3);
    tick_n(40);
    CHECK(r32(0x8013FF84u) == 5, "held request fires from title after exit");
    CHECK(r8(0x8013FF9Bu) == 0, "track byte = re-warp track");

    reset_guest(4);
    w8(0x8013FF95u, 1);
    w8(0x8013FF97u, 1);
    aero_warp_request(1, 3);
    tick_n(40);
    CHECK(r8(0x8013FF95u) == 3, "explicit craft forged");
    CHECK(r8(0x8013FF97u) == 0, "duplicate-craft colour flag cleared");
    CHECK(aero_warp_track() == 2, "explicit warp track is published");
    CHECK(aero_warp_craft() == 4, "explicit craft is published one-based");

    warp_loader_stub_reset();
    reset_guest(4);
    aero_warp_request(4, -1);
    tick_n(40);
    CHECK(r8(0x8013FF9Bu) == 4, "track 4 written to RP_TRACK");
    CHECK(warp_loader_stub_last_group() == 2, "loader saw RP_GROUP = 2 for track >= 4");

    warp_loader_stub_reset();
    reset_guest(4);
    w8(0x8013FFAAu, 0);
    aero_warp_request(0, -1);
    tick_n(40);
    CHECK(warp_loader_stub_called() == 0, "loader not invoked while block uninitialized");

    if (failures == 0) printf("test_warp_gating: all checks passed\n");
    return failures == 0 ? 0 : 1;
}

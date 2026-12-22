
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>

#include "recomp.h"
#include "aero_region.h"
#include "aero_log.h"
#include "aero_port_seams.h"


#define SCENE_CUR   AERO_ADDR(0x8013FF80u, 0x8013D000u)
#define SCENE_REQ   AERO_ADDR(0x8013FF84u, 0x8013D004u)
#define SCENE_PHASE AERO_ADDR(0x8013FF88u, 0x8013D008u)
#define SCENE_TRANS AERO_ADDR(0x8013FF8Cu, 0x8013D00Cu)
#define SCENE_RACE  5
#define SCENE_MENU  4
#define PHASE_ENTRY 6
#define TRANS_EXIT  7

#define RP_MODE    AERO_ADDR(0x8013FF90u, 0x8013D010u)
#define RP_GROUP   AERO_ADDR(0x8013FF94u, 0x8013D014u)
#define MENU_GROUP AERO_ADDR(0x8008F248u, 0x8008D1A8u)
#define RP_CRAFT1  AERO_ADDR(0x8013FF95u, 0x8013D015u)
#define RP_DUPCOL  AERO_ADDR(0x8013FF97u, 0x8013D017u)
#define RP_TRACK   AERO_ADDR(0x8013FF9Bu, 0x8013D01Bu)
#define RP_MENU9C  AERO_ADDR(0x8013FF9Cu, 0x8013D01Cu)
#define RP_INITED  AERO_ADDR(0x8013FFAAu, 0x8013D02Au)

#define COURSE_TAB AERO_ADDR(0x8013FF44u, 0x8013CFC4u)

#define GO_EE9C    AERO_ADDR(0x8008EE9Cu, 0x8008CDFCu)
#define LATCH_EF50 AERO_ADDR(0x8008EF50u, 0x8008CEB0u)
#define LATCH_EF54 AERO_ADDR(0x8008EF54u, 0x8008CEB4u)
#define LATCH_EF58 AERO_ADDR(0x8008EF58u, 0x8008CEB8u)
#define STATE_F294 AERO_ADDR(0x8008F294u, 0x8008D1F4u)
#define HALF_109BDC AERO_ADDR(0x80109BDCu, 0x80106CCCu)
#define GAME_MODE  AERO_ADDR(0x8008F290u, 0x8008D1F0u)
#define TRACK_TAB  AERO_ADDR(0x80081F30u, 0x80081CC0u)
#define TRACK_REC  AERO_ADDR(0x8008B318u, 0x8008AEC8u)

static const char* const aero_scene_table[6] = {
    "CANYON RUSH", "BIKINI ISLAND", "CHINATOWN",
    "NEO ARENA",   "CHINATOWN JAM", "NEO SPEED WAY",
};

static _Atomic uint32_t g_warp_request;
static _Atomic int g_warp_applied;
static _Atomic int g_warp_track;
static _Atomic int g_warp_craft;
static _Atomic int g_warp_failed;

int aero_warp_applied(void) {
    return atomic_load_explicit(&g_warp_applied, memory_order_relaxed);
}

int aero_warp_track(void) {
    return atomic_load_explicit(&g_warp_track, memory_order_relaxed);
}

int aero_warp_craft(void) {
    return atomic_load_explicit(&g_warp_craft, memory_order_relaxed);
}

int aero_warp_failed(void) {
    return atomic_load_explicit(&g_warp_failed, memory_order_relaxed);
}

void aero_warp_request(int track0, int craft) {
    if (track0 < 0 || track0 > 5) return;
    uint32_t req = 0x80000000u | (uint32_t)(track0 & 0xFF);
    req |= ((uint32_t)(craft < 0 ? 0xFF : (craft & 0xFF)) << 8);
    atomic_store_explicit(&g_warp_request, req, memory_order_relaxed);
}

static void parse_env_request(void) {
    const char* env = getenv("AERO_WARP");
    if (env == NULL || env[0] == '\0') return;
    int track = (int)strtol(env, NULL, 10);
    int craft = 0;
    const char* c = env;
    while (*c != '\0' && *c != ':') c++;
    if (*c == ':') craft = (int)strtol(c + 1, NULL, 10);
    if (track < 1 || track > 6 || craft < 0 || craft > 10) {
        AERO_LOG_WARN("warp", "AERO_WARP=%s invalid: track 1-6[, craft 1-10]\n", env);
        atomic_store_explicit(&g_warp_failed, 1, memory_order_relaxed);
        return;
    }
    aero_warp_request(track - 1, craft - 1);
}

void aero_warp_tick(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    static int env_parsed;
    if (!env_parsed) {
        env_parsed = 1;
        parse_env_request();
    }
    uint32_t cur = (uint32_t)MEM_W(0, (gpr)(int32_t)SCENE_CUR);
    uint32_t tgt = (uint32_t)MEM_W(0, (gpr)(int32_t)SCENE_REQ);
    static uint32_t stable_scene = ~0u;
    static int stable_ticks;
    if (cur != stable_scene || cur != tgt) {
        stable_scene = (cur == tgt) ? cur : ~0u;
        stable_ticks = 0;
    }
    stable_ticks++;

    uint32_t req = atomic_load_explicit(&g_warp_request, memory_order_relaxed);
    if (!(req & 0x80000000u)) return;

    if (MEM_BU(0, (gpr)(int32_t)RP_INITED) != 1) return;
    if (cur != tgt) return;
    if (stable_ticks < 30) return;

    if (cur == SCENE_RACE) {
        MEM_W(0, (gpr)(int32_t)SCENE_TRANS) = TRANS_EXIT;
        return;
    }
    if (cur == 2) {
        MEM_W(0, (gpr)(int32_t)SCENE_REQ)   = 3;
        MEM_W(0, (gpr)(int32_t)SCENE_PHASE) = PHASE_ENTRY;
        return;
    }
    if (cur != 3 && cur != SCENE_MENU) return;
    if (!atomic_compare_exchange_strong_explicit(&g_warp_request, &req, 0,
                                                 memory_order_relaxed,
                                                 memory_order_relaxed)) {
        return;
    }

    int track = (int)(req & 0xFF);
    int craft = (int)((req >> 8) & 0xFF);
    atomic_store_explicit(&g_warp_applied, 1, memory_order_relaxed);
    atomic_store_explicit(&g_warp_track, track + 1, memory_order_relaxed);
    atomic_store_explicit(&g_warp_craft, craft == 0xFF ? 0 : craft + 1, memory_order_relaxed);

    MEM_W(0, (gpr)(int32_t)GAME_MODE)  = 0;
    MEM_B(0, (gpr)(int32_t)RP_MODE)    = 4;
    MEM_B(0, (gpr)(int32_t)RP_MENU9C)  = 6;
    if (craft != 0xFF) {
        MEM_B(0, (gpr)(int32_t)RP_CRAFT1)  = (int8_t)craft;
        MEM_B(0, (gpr)(int32_t)RP_DUPCOL)  = 0;
    }
    MEM_B(0, (gpr)(int32_t)RP_TRACK)   = (int8_t)track;
    {
        int8_t group = (int8_t)((track < 4) ? 1 : 2);
        MEM_B(0, (gpr)(int32_t)MENU_GROUP) = group;
        MEM_B(0, (gpr)(int32_t)RP_GROUP)   = group;
    }
    MEM_W(0, (gpr)(int32_t)GO_EE9C)    = 1;
    MEM_B(0, (gpr)(int32_t)LATCH_EF50) = 0;
    MEM_B(0, (gpr)(int32_t)LATCH_EF54) = 0;
    MEM_B(0, (gpr)(int32_t)LATCH_EF58) = 1;
    MEM_W(0, (gpr)(int32_t)STATE_F294) = 0;
    MEM_H(0, (gpr)(int32_t)HALF_109BDC) = 0;
    LOOKUP_FUNC(AERO_ADDR(0x80036C54u, 0x80037838u))(rdram, ctx);
    uint32_t track_ptr = (uint32_t)MEM_W(0, (gpr)(int32_t)(TRACK_TAB + 4u * (uint32_t)track));
    MEM_W(0, (gpr)(int32_t)(TRACK_REC + 20u * (uint32_t)track)) = (int32_t)track_ptr;
    MEM_W(0, (gpr)(int32_t)COURSE_TAB)  = 0;
    MEM_W(0, (gpr)(int32_t)SCENE_PHASE) = PHASE_ENTRY;
    MEM_W(0, (gpr)(int32_t)SCENE_REQ)   = SCENE_RACE;

    AERO_LOG_INFO("warp", "%s: game-mode 0 race, craft %d (from scene %u)\n",
            aero_scene_table[track],
            (int)(int8_t)MEM_B(0, (gpr)(int32_t)RP_CRAFT1) + 1, cur);
}

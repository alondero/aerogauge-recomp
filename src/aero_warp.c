
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>

#include "recomp.h"
#include "aero_region.h"
#include "aero_log.h"
#include "aero_port_seams.h"
#include "aero_course_record_layout.h"
#include "aero_guest.h"

#define REQUEST_PENDING (1u << 31)

enum {
    REQUEST_FIELD_MASK = 0xFF,
    REQUEST_CRAFT_SHIFT = 8,
    KEEP_CRAFT = 0xFF,
    SETTLED_TICKS = 30,
    NEEDED_PLACE = 6,
};

static const char* const aero_scene_table[COURSE_COUNT] = {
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
    if (track0 < 0 || track0 >= COURSE_COUNT) return;
    uint32_t req = REQUEST_PENDING | (uint32_t)(track0 & REQUEST_FIELD_MASK);
    req |= ((uint32_t)(craft < 0 ? KEEP_CRAFT : (craft & REQUEST_FIELD_MASK)) << REQUEST_CRAFT_SHIFT);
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
    if (track < 1 || track > COURSE_COUNT || craft < 0 || craft > CRAFT_COUNT) {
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
    uint32_t cur = (uint32_t)GLOBAL_W(SCENE_CURRENT);
    uint32_t tgt = (uint32_t)GLOBAL_W(SCENE_REQUESTED);
    static uint32_t stable_scene = ~0u;
    static int stable_ticks;
    if (cur != stable_scene || cur != tgt) {
        stable_scene = (cur == tgt) ? cur : ~0u;
        stable_ticks = 0;
    }
    stable_ticks++;

    uint32_t req = atomic_load_explicit(&g_warp_request, memory_order_relaxed);
    if (!(req & REQUEST_PENDING)) return;

    if (MEM_BU(SETUP_HANDICAP, RACE_SETUP) != HANDICAP_ON) return;
    if (cur != tgt) return;
    if (stable_ticks < SETTLED_TICKS) return;

    if (cur == SCENE_RACE) {
        GLOBAL_W(SCENE_TRANSITION) = PHASE_LEAVE;
        return;
    }
    if (cur == SCENE_SEQUENCE) {
        GLOBAL_W(SCENE_REQUESTED)   = SCENE_TITLE;
        GLOBAL_W(SCENE_PHASE) = PHASE_EXIT;
        return;
    }
    if (cur != SCENE_TITLE && cur != SCENE_MAIN_MENU) return;
    if (!atomic_compare_exchange_strong_explicit(&g_warp_request, &req, 0,
                                                 memory_order_relaxed,
                                                 memory_order_relaxed)) {
        return;
    }

    int track = (int)(req & REQUEST_FIELD_MASK);
    int craft = (int)((req >> REQUEST_CRAFT_SHIFT) & REQUEST_FIELD_MASK);
    atomic_store_explicit(&g_warp_applied, 1, memory_order_relaxed);
    atomic_store_explicit(&g_warp_track, track + 1, memory_order_relaxed);
    atomic_store_explicit(&g_warp_craft, craft == KEEP_CRAFT ? 0 : craft + 1, memory_order_relaxed);

    GLOBAL_W(MENU_MODE)  = MENU_MODE_CHAMPIONSHIP;
    MEM_B(SETUP_MODE, RACE_SETUP)    = RACE_MODE_CHAMPIONSHIP_QUALIFYING;
    MEM_B(SETUP_NEEDED_PLACE, RACE_SETUP)  = NEEDED_PLACE;
    if (craft != KEEP_CRAFT) {
        MEM_B(SETUP_CRAFT, RACE_SETUP)  = (int8_t)craft;
        MEM_B(SETUP_PAINT, RACE_SETUP)  = 0;
    }
    MEM_B(SETUP_COURSE, RACE_SETUP)   = (int8_t)track;
    {
        int8_t difficulty = (int8_t)((track < COURSE_CHINATOWN_JAM) ? DIFFICULTY_INTERMEDIATE : DIFFICULTY_EXPERT);
        GLOBAL_B(DIFFICULTY_CHOICE) = difficulty;
        MEM_B(SETUP_DIFFICULTY, RACE_SETUP)   = difficulty;
    }
    GLOBAL_W(MENU_FADE_FINISHED)    = 1;
    GLOBAL_B(LAUNCH_FADING) = 0;
    GLOBAL_B(LAUNCH_MUSIC_OFF) = 0;
    GLOBAL_B(LAUNCH_STARTS) = 1;
    GLOBAL_W(MENU_PHASE) = MENU_PHASE_CRAFT;
    GLOBAL_H(MUSIC_VOLUME_LEVEL) = 0;
    LOOKUP_FUNC(AERO_ENTRY(aero_load_staff_ghost))(rdram, ctx);
    const uint32_t course = (uint32_t)track;
    const int32_t zones = POINTEE_W(ELEMENT_ADDRESS_W(COURSE_SOUND_ZONES, course));
    POINTEE_W(ADD32(COURSE_RACE_ROW_SOUND_ZONES, course * COURSE_TABLE_SIZE)) = zones;
    GLOBAL_W(COURSE_OBJECT_TABLE)  = 0;
    GLOBAL_W(SCENE_PHASE) = PHASE_EXIT;
    GLOBAL_W(SCENE_REQUESTED)   = SCENE_RACE;

    AERO_LOG_INFO("warp", "%s: game-mode 0 race, craft %d (from scene %u)\n",
            aero_scene_table[track],
            (int)(int8_t)MEM_B(SETUP_CRAFT, RACE_SETUP) + 1, cur);
}

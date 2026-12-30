
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recomp.h"
#include "aero_region.h"
#include "aero_log.h"
#include "aero_port_seams.h"
#include "aero_guest.h"
#include "aero_race_options.h"

extern void ultramodern_relink_thread_contexts(uint8_t* rdram);

extern uint64_t osGetTime(void);

#define RDRAM_SNAP_SIZE 0x800000u

#define STATE_MAGIC "AEROSTAT"
#define STATE_VERSION 3u
#define STATE_VERSION_WITHOUT_DROPPED_LAP 2u
#define SETTLED_TICKS 30
typedef struct {
    char     magic[8];
    uint32_t version;
    uint32_t rdram_size;
    uint32_t scene;
    uint32_t region;
    uint64_t os_time;
} state_header_t;

#define DEFAULT_STATE_PATH AERO_BRANCH("aero_savestate.astate", "aero_savestate.jp.rev_a.astate")

#define REQ_SAVE 0x1u
#define REQ_LOAD 0x2u
static _Atomic uint32_t g_req;

static const char* slot_path(void) {
    const char* p = getenv("AERO_STATE_FILE");
    return (p != NULL && p[0] != '\0') ? p : DEFAULT_STATE_PATH;
}

static void do_save(uint8_t* rdram, const char* path) {
    char tmp[1100];
    if ((size_t)snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= sizeof(tmp)) {
        AERO_LOG_ERROR("savestate", "save: path too long: %s\n", path);
        return;
    }
    FILE* f = fopen(tmp, "wb");
    if (f == NULL) {
        AERO_LOG_ERROR("savestate", "save: cannot open %s for write\n", tmp);
        return;
    }
    state_header_t h;
    memset(&h, 0, sizeof(h));
    memcpy(h.magic, STATE_MAGIC, 8);
    h.version    = STATE_VERSION;
    h.region     = AERO_BRANCH(0u, 1u);
    h.rdram_size = RDRAM_SNAP_SIZE;
    h.scene      = (uint32_t)GLOBAL_W(SCENE_CURRENT);
    h.os_time    = osGetTime();
    const uint32_t dropped_lap = aero_race_best_dropped_lap();
    int ok = (fwrite(&h, 1, sizeof(h), f) == sizeof(h)) &&
             (fwrite(rdram, 1, RDRAM_SNAP_SIZE, f) == RDRAM_SNAP_SIZE) &&
             (fwrite(&dropped_lap, 1, sizeof(dropped_lap), f) == sizeof(dropped_lap));
    ok = ok && (fflush(f) == 0);
    fclose(f);
    if (!ok) {
        AERO_LOG_ERROR("savestate", "save: write failed for %s\n", path);
        remove(tmp);
        return;
    }
    if (rename(tmp, path) != 0) {
        remove(path);
        if (rename(tmp, path) != 0) {
            AERO_LOG_ERROR("savestate", "save: could not publish %s; snapshot kept at %s\n", path, tmp);
            return;
        }
    }
    AERO_LOG_INFO("savestate", "saved %u bytes to %s (scene=%u)\n",
            RDRAM_SNAP_SIZE, path, h.scene);
}

static void do_load(uint8_t* rdram, const char* path) {
    FILE* f = fopen(path, "rb");
    if (f == NULL) {
        AERO_LOG_ERROR("savestate", "load: cannot open %s\n", path);
        return;
    }
    state_header_t h;
    if (fread(&h, 1, sizeof(h), f) != sizeof(h) ||
        memcmp(h.magic, STATE_MAGIC, 8) != 0) {
        AERO_LOG_ERROR("savestate", "load: %s is not a save-state (bad magic)\n", path);
        fclose(f);
        return;
    }
    const int has_dropped_lap = h.version == STATE_VERSION;
    if ((!has_dropped_lap && h.version != STATE_VERSION_WITHOUT_DROPPED_LAP) || h.rdram_size != RDRAM_SNAP_SIZE ||
        h.region != AERO_BRANCH(0u, 1u)) {
        AERO_LOG_ERROR("savestate", "load: %s version/size/region mismatch (v%u size %u)\n",
                path, h.version, h.rdram_size);
        fclose(f);
        return;
    }
    uint8_t* buf = (uint8_t*)malloc(RDRAM_SNAP_SIZE);
    if (buf == NULL) {
        AERO_LOG_ERROR("savestate", "load: out of memory\n");
        fclose(f);
        return;
    }
    size_t got = fread(buf, 1, RDRAM_SNAP_SIZE, f);
    uint32_t dropped_lap = 0;
    const int complete = got == RDRAM_SNAP_SIZE &&
        (!has_dropped_lap || fread(&dropped_lap, 1, sizeof(dropped_lap), f) == sizeof(dropped_lap));
    fclose(f);
    if (!complete) {
        AERO_LOG_ERROR("savestate", "load: %s truncated (%zu/%u bytes)\n",
                path, got, RDRAM_SNAP_SIZE);
        free(buf);
        return;
    }
    memcpy(rdram, buf, RDRAM_SNAP_SIZE);
    aero_race_restore_options(rdram, dropped_lap);
    free(buf);
    ultramodern_relink_thread_contexts(rdram);
    {
        uint64_t delta = osGetTime() - h.os_time;
        uint64_t t = ((uint64_t)(uint32_t)GLOBAL_W(TIME_ANCHOR) << 32) |
                      (uint64_t)(uint32_t)MEM_W(U64_LOW, TIME_ANCHOR);
        t += delta;
        GLOBAL_W(TIME_ANCHOR) = (int32_t)(uint32_t)(t >> 32);
        MEM_W(U64_LOW, TIME_ANCHOR) = (int32_t)(uint32_t)t;
    }
    AERO_LOG_INFO("savestate", "loaded %u bytes from %s (scene=%u)\n",
            RDRAM_SNAP_SIZE, path, h.scene);
}

void aero_savestate_request_save(void) {
    atomic_fetch_or_explicit(&g_req, REQ_SAVE, memory_order_relaxed);
    AERO_LOG_INFO("savestate", "F7: save requested (slot %s); fires at the next settled frame\n",
            slot_path());
}
void aero_savestate_request_load(void) {
    atomic_fetch_or_explicit(&g_req, REQ_LOAD, memory_order_relaxed);
    AERO_LOG_INFO("savestate", "F8: load requested (slot %s); fires at the next settled frame\n",
            slot_path());
}

void aero_savestate_tick(uint8_t* rdram) {
    static int env_checked;
    static const char* env_load;
    static int load_at_scene;
    static int load_delay;
    static int load_ticks;
    static const char* env_save;
    static int save_target_scene;
    static int save_delay;
    static int save_ticks;
    if (!env_checked) {
        env_checked = 1;
        const char* l = getenv("AERO_STATE_LOAD");
        env_load = (l != NULL && l[0] != '\0') ? l : NULL;
        const char* lm = getenv("AERO_STATE_LOAD_SCENE");
        load_at_scene = (lm != NULL) ? atoi(lm) : SCENE_TITLE;
        const char* ld = getenv("AERO_STATE_LOAD_DELAY");
        load_delay = (ld != NULL) ? atoi(ld) : 0;
        const char* s = getenv("AERO_STATE_SAVE");
        env_save = (s != NULL && s[0] != '\0') ? s : NULL;
        const char* st = getenv("AERO_STATE_SAVE_SCENE");
        save_target_scene = (st != NULL) ? atoi(st) : SCENE_RACE;
        const char* d = getenv("AERO_STATE_SAVE_DELAY");
        save_delay = (d != NULL) ? atoi(d) : 0;
    }

    int scene = (int32_t)GLOBAL_W(SCENE_CURRENT);

    uint32_t req_scene = (uint32_t)GLOBAL_W(SCENE_REQUESTED);
    uint32_t phase     = (uint32_t)GLOBAL_W(SCENE_PHASE);
    static uint32_t stable_scene = ~0u;
    static int stable_ticks;
    if ((uint32_t)scene != stable_scene || (uint32_t)scene != req_scene) {
        stable_scene = ((uint32_t)scene == req_scene) ? (uint32_t)scene : ~0u;
        stable_ticks = 0;
    }
    stable_ticks++;
    int settled = ((uint32_t)scene == req_scene) && stable_ticks >= SETTLED_TICKS &&
                  (scene != SCENE_RACE || phase == PHASE_RACING);

    if (env_load != NULL && scene == load_at_scene && settled) {
        if (load_ticks++ >= load_delay) {
            const char* p = env_load;
            env_load = NULL;
            do_load(rdram, p);
            return;
        }
    }

    if (env_save != NULL && scene == save_target_scene && settled) {
        if (save_ticks++ >= save_delay) {
            const char* p = env_save;
            env_save = NULL;
            do_save(rdram, p);
            return;
        }
    }

    if (scene < SCENE_SEQUENCE || !settled) {
        static int held_logged;
        uint32_t pending = atomic_load_explicit(&g_req, memory_order_relaxed);
        if (pending != 0 && !held_logged) {
            held_logged = 1;
            AERO_LOG_INFO("savestate", "request held: scene not settled "
                            "(scene=%d req=%u phase=%u stable_ticks=%d); fires when it settles\n",
                    scene, req_scene, phase, stable_ticks);
        } else if (pending == 0) {
            held_logged = 0;
        }
        return;
    }
    uint32_t req = atomic_exchange_explicit(&g_req, 0, memory_order_relaxed);
    if (req == 0) return;
    if (req & REQ_LOAD) do_load(rdram, slot_path());
    else if (req & REQ_SAVE) do_save(rdram, slot_path());
}

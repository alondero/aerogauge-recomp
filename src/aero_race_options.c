#include "aero_race_options.h"

#include <stdatomic.h>

#include "aero_course_record_layout.h"
#include "aero_guest_math.h"
#include "aero_race.h"
#include "aero_settings.h"

enum { RACE_CAMERA_COUNT = 4, CAMERAS_PER_VIEW = 2 };

static atomic_int menu_open;
static atomic_int restart_requested;
static atomic_int mirrored;
static int frozen;
static int custom_length;
static uint32_t frames;
static uint32_t best_dropped_lap;

void aero_race_set_menu_open(int open) { atomic_store_explicit(&menu_open, open, memory_order_relaxed); }

void aero_race_request_restart(void) { atomic_store_explicit(&restart_requested, 1, memory_order_relaxed); }

void aero_race_options_tick(void) { ++frames; }

uint32_t aero_race_options_frames(void) { return frames; }

static int is_player_race(uint8_t* rdram) {
    const int32_t mode = aero_race_mode(rdram);
    return mode >= RACE_MODE_TIME_ATTACK && mode <= RACE_MODE_VERSUS;
}

int aero_race_update_freeze(uint8_t* rdram) {
    const int32_t phase = GLOBAL_W(SCENE_PHASE);
    frozen = atomic_load_explicit(&menu_open, memory_order_relaxed) != 0 &&
             aero_setting_int(AERO_SETTING_PAUSE_ON_MENU) != 0 && is_player_race(rdram) &&
             (phase == PHASE_COUNTDOWN || phase == PHASE_RACING) && GLOBAL_W(SCENE_TRANSITION) == phase;
    return frozen;
}

int aero_race_is_frozen(void) { return frozen; }

int aero_race_takes_restart(uint8_t* rdram) {
    if (atomic_exchange_explicit(&restart_requested, 0, memory_order_relaxed) == 0) return 0;
    const int32_t phase = GLOBAL_W(SCENE_PHASE);
    return is_player_race(rdram) && GLOBAL_W(SCENE_REQUESTED) == SCENE_RACE &&
           (phase == PHASE_COUNTDOWN || phase == PHASE_RACING || phase == PHASE_PAUSED);
}

int aero_race_offers_retry(uint8_t* rdram) {
    return aero_race_mode(rdram) == RACE_MODE_TIME_ATTACK || aero_setting_int(AERO_SETTING_QUICK_RESTART) != 0;
}

static int is_race_with_rivals(int32_t mode) {
    return mode == RACE_MODE_SINGLE_RACE || mode == RACE_MODE_CHAMPIONSHIP || mode == RACE_MODE_VERSUS;
}

int8_t aero_race_laps(int32_t mode, int8_t laps) {
    custom_length = 0;
    if (!is_race_with_rivals(mode)) return laps;
    const int chosen = aero_setting_int(AERO_SETTING_CUSTOM_LAP_COUNT);
    custom_length = chosen > 0 && chosen != laps;
    return custom_length ? (int8_t)chosen : laps;
}

static int32_t course_laps(uint8_t* rdram) {
    return MEM_B(MEM_B(SETUP_COURSE, RACE_SETUP), COURSE_LAP_COUNTS);
}

int aero_race_is_custom_length(void) { return custom_length; }

void aero_race_begin_options(uint8_t* rdram) {
    best_dropped_lap = 0;
    aero_mirror_begin_race(rdram);
}

void aero_race_restore_options(uint8_t* rdram, uint32_t dropped_lap) {
    const int32_t mode = aero_race_mode(rdram);
    best_dropped_lap = dropped_lap;
    aero_mirror_begin_race(rdram);
    custom_length = is_race_with_rivals(mode) && MEM_B(RACE_LAPS, RACE_STATE) != course_laps(rdram);
}

uint32_t aero_race_scale_to_length(uint8_t* rdram, uint32_t value) {
    if (!custom_length || course_laps(rdram) <= 0) return value;
    return (uint32_t)((uint64_t)value * (uint32_t)MEM_B(RACE_LAPS, RACE_STATE) / (uint32_t)course_laps(rdram));
}

uint32_t aero_race_time_limit(uint8_t* rdram, uint32_t retail) {
    const uint32_t scaled = aero_race_scale_to_length(rdram, retail);
    return scaled > retail ? scaled : retail;
}

int32_t aero_race_full_laps(uint8_t* rdram, int32_t shown) {
    return custom_length ? MEM_B(RACE_LAPS, RACE_STATE) : shown;
}

int32_t aero_race_lap_slot(int32_t lap) { return custom_length && lap > AERO_LAPS_KEPT ? AERO_LAPS_KEPT : lap; }

void aero_race_make_room_for_lap(uint8_t* rdram, gpr racer, int32_t lap) {
    if (lap <= AERO_LAPS_KEPT || !custom_length) return;
    const gpr times = ADD32(racer, RACER_LAP_TIMES);
    const gpr distances = ADD32(racer, RACER_LAP_DISTANCES);
    const uint32_t dropped = (uint32_t)ELEMENT_W(times, 1);
    ELEMENT_W(times, 0) = (int32_t)((uint32_t)ELEMENT_W(times, 0) + dropped / 1000 * 1000);
    if (racer == aero_racer(0) && (best_dropped_lap == 0 || dropped < best_dropped_lap)) {
        best_dropped_lap = dropped;
    }
    for (int32_t slot = 1; slot < AERO_LAPS_KEPT; ++slot) {
        ELEMENT_W(times, slot) = ELEMENT_W(times, slot + 1);
        ELEMENT_W(distances, slot) = ELEMENT_W(distances, slot + 1);
    }
    ELEMENT_W(times, AERO_LAPS_KEPT) = 0;
    ELEMENT_W(distances, AERO_LAPS_KEPT) = 0;
}

int32_t aero_race_shown_laps(int32_t laps) {
    return custom_length && laps > AERO_LAPS_SHOWN ? AERO_LAPS_SHOWN : laps;
}

int8_t aero_race_shown_lap(int32_t laps, int32_t lap) {
    if (!custom_length || laps <= AERO_LAPS_SHOWN) return (int8_t)lap;
    if (lap > laps) return AERO_LAPS_SHOWN + 1;
    return (int8_t)(lap < AERO_LAPS_SHOWN ? lap : AERO_LAPS_SHOWN);
}

uint32_t aero_race_dropped_time(uint8_t* rdram, gpr racer, int32_t laps) {
    return custom_length && laps > AERO_LAPS_KEPT ? (uint32_t)MEM_W(RACER_LAP_TIMES, racer) : 0;
}

uint32_t aero_race_best_dropped_lap(void) { return best_dropped_lap; }

void aero_mirror_begin_race(uint8_t* rdram) {
    const int32_t mode = aero_race_mode(rdram);
    atomic_store_explicit(&mirrored, aero_setting_int(AERO_SETTING_MIRROR_MODE) != 0 &&
                          mode > RACE_MODE_TIME_ATTACK && mode <= RACE_MODE_VERSUS, memory_order_relaxed);
}

int aero_mirror_latched(void) { return atomic_load_explicit(&mirrored, memory_order_relaxed); }

int aero_mirror_active(uint8_t* rdram) {
    return aero_mirror_latched() != 0 && GLOBAL_W(SCENE_CURRENT) == SCENE_RACE &&
           is_player_race(rdram);
}

int32_t aero_mirror_steering(uint8_t* rdram, int32_t stick) { return aero_mirror_active(rdram) ? -stick : stick; }

void aero_mirror_camera(uint8_t* rdram, gpr scene_camera, gpr projection) {
    const uint32_t offset = (uint32_t)SUB32(scene_camera, CAMERAS);
    const int shows_course = offset / RACE_CAMERA_SIZE % CAMERAS_PER_VIEW == 0;
    if (offset >= RACE_CAMERA_COUNT * RACE_CAMERA_SIZE || !shows_course || !aero_mirror_active(rdram)) return;
    STORE_POINTEE_F32(projection, -POINTEE_F32(projection));
}

uint32_t aero_mirror_pan(uint8_t* rdram, uint32_t pan) {
    enum { LOUDEST_RIGHT = 127 };
    return aero_mirror_active(rdram) && aero_race_mode(rdram) != RACE_MODE_VERSUS ? LOUDEST_RIGHT - pan : pan;
}

int aero_unlocks_everything(void) { return aero_setting_int(AERO_SETTING_UNLOCK_ALL_CONTENT) != 0; }

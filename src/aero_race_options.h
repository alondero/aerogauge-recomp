#ifndef AERO_RACE_OPTIONS_H
#define AERO_RACE_OPTIONS_H

#include "recomp.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { AERO_LAPS_KEPT = 6, AERO_LAPS_SHOWN = 5 };

void aero_race_set_menu_open(int open);
void aero_race_request_restart(void);

void aero_race_options_tick(void);
uint32_t aero_race_options_frames(void);
int aero_race_update_freeze(uint8_t* rdram);
int aero_race_is_frozen(void);
int aero_race_takes_restart(uint8_t* rdram);
int aero_race_offers_retry(uint8_t* rdram);

int aero_skip_qualifying(uint8_t* rdram, recomp_context* ctx);

int8_t aero_race_laps(int32_t mode, int8_t laps);
int aero_race_is_custom_length(void);
void aero_race_begin_options(uint8_t* rdram);
void aero_race_restore_options(uint8_t* rdram, uint32_t dropped_lap);
uint32_t aero_race_scale_to_length(uint8_t* rdram, uint32_t value);
uint32_t aero_race_time_limit(uint8_t* rdram, uint32_t retail);
int32_t aero_race_full_laps(uint8_t* rdram, int32_t shown);
int32_t aero_race_lap_slot(int32_t lap);
void aero_race_make_room_for_lap(uint8_t* rdram, gpr racer, int32_t lap);
int32_t aero_race_shown_laps(int32_t laps);
int8_t aero_race_shown_lap(int32_t laps, int32_t lap);
uint32_t aero_race_dropped_time(uint8_t* rdram, gpr racer, int32_t laps);
uint32_t aero_race_best_dropped_lap(void);

void aero_mirror_begin_race(uint8_t* rdram);
int aero_mirror_latched(void);
int aero_mirror_active(uint8_t* rdram);
int32_t aero_mirror_steering(uint8_t* rdram, int32_t stick);
void aero_mirror_camera(uint8_t* rdram, gpr scene_camera, gpr projection);
uint32_t aero_mirror_pan(uint8_t* rdram, uint32_t pan);

int aero_unlocks_everything(void);

#ifdef __cplusplus
}
#endif

#endif

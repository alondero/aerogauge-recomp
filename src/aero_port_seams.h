#ifndef AERO_PORT_SEAMS_H
#define AERO_PORT_SEAMS_H

#include "recomp.h"

#ifdef __cplusplus
extern "C" {
#endif

void aero_haptics_frame(uint8_t* rdram);
void aero_warp_tick(uint8_t* rdram, recomp_context* ctx);
void aero_savestate_tick(uint8_t* rdram);
typedef struct {
    float throttle;
    float brake;
} AeroPedals;

AeroPedals aero_analog_pedals(int player);
int aero_turbo_boost_tick(uint8_t* rdram, gpr car);
int aero_turbo_boost_start(uint8_t* rdram, gpr car);
void aero_haptics_race_tick(uint8_t* rdram, gpr car);
float aero_cheat_damage(uint8_t* rdram, gpr car, float collision);
void aero_cheat_standings(uint8_t* rdram);
int aero_sim_steps_per_frame(void);
void aero_audio_sched_schedule(uint8_t* rdram, gpr scheduler);
int aero_full_track_sections(uint8_t* rdram, recomp_context* ctx);
int aero_full_track_objects(uint8_t* rdram, recomp_context* ctx);
void aero_full_track_begin_view(uint8_t* rdram, gpr scene_camera);
uint32_t aero_full_track_visible_list(uint32_t display_list);
int aero_full_track_hides(uint8_t* rdram, gpr node);
void aero_craft_light_published(uint8_t* rdram, gpr car, gpr light);
void aero_scene_overlays_finish_view(uint8_t* rdram, gpr holder, gpr scene_camera, int view);
void aero_ws_hud_scan_begin(uint8_t* rdram);
void aero_ws_hud_frame_end(uint8_t* rdram);
int aero_ws_pin_left_begin(uint8_t* rdram, gpr holder);
void aero_ws_pin_left_end(uint8_t* rdram, gpr holder, int opened);
void aero_ws_message_begin(uint8_t* rdram, gpr cursor);
void aero_ws_message_end(uint8_t* rdram, gpr cursor);

#ifdef __cplusplus
}
#endif

#endif

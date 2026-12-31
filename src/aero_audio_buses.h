#ifndef AERO_AUDIO_BUSES_H
#define AERO_AUDIO_BUSES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { AERO_MUSIC_KEEP, AERO_MUSIC_STOP, AERO_MUSIC_PLAY } AeroMusicChange;

typedef struct {
    AeroMusicChange change;
    uint32_t song;
    int playing;
    float level;
} AeroMusicState;

typedef int (*AeroMusicFollower)(const AeroMusicState* state);

void aero_set_music_follower(AeroMusicFollower follower);
int32_t aero_music_bus_volume(const AeroMusicState* state, int32_t volume);
int32_t aero_effect_bus_volume(uint32_t slot, uint32_t sound, int32_t volume);

#ifdef __cplusplus
}
#endif

#endif

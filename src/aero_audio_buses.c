#include "aero_audio_buses.h"

#include <stdatomic.h>
#include <stddef.h>

#include "aero_race_layout.h"
#include "aero_settings.h"
#include "aero_sound_numbers.h"

enum { ANNOUNCER_EFFECT_SLOT = 6, FULL_PERCENT = 100 };

static _Atomic(AeroMusicFollower) music_follower;

void aero_set_music_follower(AeroMusicFollower follower) {
    atomic_store_explicit(&music_follower, follower, memory_order_release);
}

static int32_t scale(int32_t volume, AeroSetting bus) {
    const int32_t percent = aero_setting_int(bus);
    return percent == FULL_PERCENT ? volume : volume * percent / FULL_PERCENT;
}

int32_t aero_music_bus_volume(const AeroMusicState* state, int32_t volume) {
    const AeroMusicFollower follower = atomic_load_explicit(&music_follower, memory_order_acquire);
    if (follower != NULL) {
        AeroMusicState heard = *state;
        const float level = (float)volume / (float)MUSIC_FULL_VOLUME;
        heard.level = level <= 0.0f ? 0.0f : level * aero_setting(AERO_SETTING_VOLUME_MUSIC) / (float)FULL_PERCENT;
        if (follower(&heard)) return 0;
    }
    return scale(volume, AERO_SETTING_VOLUME_MUSIC);
}

int32_t aero_effect_bus_volume(uint32_t slot, uint32_t sound, int32_t volume) {
    if (sound >= SOUND_FIRST_ENGINE && sound < SOUND_FIRST_FRICTION) return scale(volume, AERO_SETTING_VOLUME_ENGINE);
    if (slot == ANNOUNCER_EFFECT_SLOT && sound != SOUND_MOVE_CURSOR) return scale(volume, AERO_SETTING_VOLUME_ANNOUNCER);
    return scale(volume, AERO_SETTING_VOLUME_SFX);
}

#include "aero_post_process.h"

#include "aero_camera_math.h"
#include "aero_settings.h"

#define BOOST_RAMP_FRAMES 6.0f
#define BOOST_BLUR_SHARE  0.4f
#define SPLIT_BLUR_SHARE  0.6f
#define SLOWEST_BLURRED   0.35f
#define PACKED_STEPS      255.0f

static float clamped(float value) {
    if (!(value > 0.0f)) return 0.0f;
    return value > 1.0f ? 1.0f : value;
}

static float percent(AeroSetting setting) { return clamped(aero_setting(setting) / 100.0f); }

float aero_post_process_speed(float car_speed) { return clamped(car_speed / AERO_CAMERA_FULL_SPEED); }

float aero_post_process_boost(float previous, int boosting) {
    return clamped(previous + (boosting ? 1.0f : -1.0f) / BOOST_RAMP_FRAMES);
}

static AeroPostProcess chosen_look(void) {
    switch (aero_setting_int(AERO_SETTING_POST_PROCESS_PRESET)) {
        case POST_PROCESS_SUBTLE: return (AeroPostProcess){0.2f, 0.25f, 0.15f, 0.5f};
        case POST_PROCESS_MODERN: return (AeroPostProcess){0.4f, 0.6f, 0.3f, 1.0f};
        case POST_PROCESS_NEON: return (AeroPostProcess){0.85f, 0.8f, 0.45f, 1.0f};
        case POST_PROCESS_CUSTOM:
            return (AeroPostProcess){percent(AERO_SETTING_BLOOM_INTENSITY), percent(AERO_SETTING_SPEED_BLUR_STRENGTH),
                                     percent(AERO_SETTING_VIGNETTE_STRENGTH),
                                     aero_setting_int(AERO_SETTING_TONEMAP_MODE) == TONEMAP_ACES ? 1.0f : 0.0f};
        default: return (AeroPostProcess){0.0f, 0.0f, 0.0f, 0.0f};
    }
}

AeroPostProcess aero_post_process_for(AeroPostProcessTelemetry telemetry) {
    AeroPostProcess effects = chosen_look();
    if (!telemetry.race_active) {
        effects.speed_blur = 0.0f;
        return effects;
    }
    const float pace = clamped((telemetry.speed - SLOWEST_BLURRED) / (1.0f - SLOWEST_BLURRED));
    const float rush = pace * ((1.0f - BOOST_BLUR_SHARE) + BOOST_BLUR_SHARE * clamped(telemetry.boost));
    effects.speed_blur *= rush * (telemetry.split_screen ? SPLIT_BLUR_SHARE : 1.0f);
    return effects;
}

static uint32_t packed(float strength) { return (uint32_t)(clamped(strength) * PACKED_STEPS + 0.5f); }

uint32_t aero_post_process_pack(AeroPostProcess effects) {
    return packed(effects.bloom) | packed(effects.speed_blur) << 8 | packed(effects.vignette) << 16 |
           packed(effects.grade) << 24;
}

int aero_post_process_is_off(AeroPostProcess effects) { return aero_post_process_pack(effects) == 0; }

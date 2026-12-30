#ifndef AERO_SETTINGS_H
#define AERO_SETTINGS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    AERO_SETTING_CAMERA_BASE_FOV,
    AERO_SETTING_CAMERA_DYNAMIC_FOV,
    AERO_SETTING_CAMERA_DYNAMIC_FOV_STRENGTH,
    AERO_SETTING_CAMERA_SHAKE_STRENGTH,
    AERO_SETTING_CAMERA_CHASE_DISTANCE,
    AERO_SETTING_CAMERA_CHASE_HEIGHT,
    AERO_SETTING_CAMERA_BANK_FOLLOW,
    AERO_SETTING_CAMERA_ULTRAWIDE_FOV_SCALING,
    AERO_SETTING_SKIP_QUALIFYING,
    AERO_SETTING_PAUSE_ON_MENU,
    AERO_SETTING_QUICK_RESTART,
    AERO_SETTING_CUSTOM_LAP_COUNT,
    AERO_SETTING_MIRROR_MODE,
    AERO_SETTING_UNLOCK_ALL_CONTENT,
    AERO_SETTING_VOLUME_MUSIC,
    AERO_SETTING_VOLUME_SFX,
    AERO_SETTING_VOLUME_ENGINE,
    AERO_SETTING_VOLUME_ANNOUNCER,
    AERO_SETTING_MUSIC_CROSSFADE_MS,
    AERO_SETTING_ANALOG_TRIGGERS,
    AERO_SETTING_AUTO_ACCELERATE_P1,
    AERO_SETTING_AUTO_ACCELERATE_P2,
    AERO_SETTING_FLIGHT_COACH,
    AERO_SETTING_FLIGHT_COACH_LEARNED,
    AERO_SETTING_POST_PROCESS_PRESET,
    AERO_SETTING_BLOOM_INTENSITY,
    AERO_SETTING_SPEED_BLUR_STRENGTH,
    AERO_SETTING_TONEMAP_MODE,
    AERO_SETTING_VIGNETTE_STRENGTH,
    AERO_SETTING_TEXTURE_FILTERING,
    AERO_SETTING_ANISOTROPIC_FILTERING,
    AERO_SETTING_UPSCALE_2D,
    AERO_SETTING_VI_FILTERING,
    AERO_SETTING_ATMOSPHERIC_HAZE,
    AERO_SETTING_COUNT
} AeroSetting;

enum { SKIP_QUALIFYING_OFF, SKIP_QUALIFYING_RANDOM_GRID, SKIP_QUALIFYING_MID_PACK, SKIP_QUALIFYING_POLE };
enum { FLIGHT_COACH_OFF, FLIGHT_COACH_HINTS, FLIGHT_COACH_FULL };
enum { POST_PROCESS_OFF, POST_PROCESS_SUBTLE, POST_PROCESS_MODERN, POST_PROCESS_NEON, POST_PROCESS_CUSTOM };
enum { TONEMAP_OFF, TONEMAP_ACES };
enum { TEXTURE_FILTERING_N64_THREE_POINT, TEXTURE_FILTERING_MODERN_BILINEAR, TEXTURE_FILTERING_NEAREST };
enum { ANISOTROPY_OFF, ANISOTROPY_4X, ANISOTROPY_8X, ANISOTROPY_16X };
enum { UPSCALE_2D_ORIGINAL, UPSCALE_2D_SCALED_ONLY, UPSCALE_2D_ALL };
enum { VI_FILTERING_LINEAR, VI_FILTERING_PIXEL_AA, VI_FILTERING_NEAREST };
enum { HAZE_ORIGINAL, HAZE_SUBTLE, HAZE_CINEMATIC, HAZE_OFF };

float aero_setting(AeroSetting setting);
int aero_setting_int(AeroSetting setting);
void aero_settings_reload(void);

#ifdef __cplusplus
}

#include <optional>
#include <string>
#include <string_view>

namespace aero::options {

enum class Store { Graphics, Enhancements };
enum class Kind { Toggle, Whole, Real, Choice };

struct Description {
    const char* key;
    const char* env;
    Store store;
    Kind kind;
    float minimum;
    float maximum;
    float initial;
    const char* const* names;
    std::optional<float> authentic;
    std::optional<float> modern;
};

enum class RunPreset { None, Authentic, Modern };

const Description& describe(AeroSetting setting);
std::optional<float> sanitize(AeroSetting setting, float value);
std::optional<float> parse(AeroSetting setting, std::string_view text);
const char* choice_name(AeroSetting setting, float value);

float stored(AeroSetting setting);
bool store(AeroSetting setting, float value);
void reset();

bool overridden(AeroSetting setting);
RunPreset run_preset();
uint32_t revision();

}
#endif

#endif

#include "aero_settings.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace aero::options {
namespace {

constexpr auto kGraphics = Store::Graphics;
constexpr auto kEnhancements = Store::Enhancements;
constexpr auto kToggle = Kind::Toggle;
constexpr auto kWhole = Kind::Whole;
constexpr auto kReal = Kind::Real;
constexpr auto kChoice = Kind::Choice;
constexpr std::nullopt_t kFree = std::nullopt;

constexpr const char* kSkipNames[] = {"Off", "RandomGrid", "MidPack", "Pole"};
constexpr const char* kCoachNames[] = {"Off", "Hints", "Full"};
constexpr const char* kPostNames[] = {"Off", "Subtle", "Modern", "Neon", "Custom"};
constexpr const char* kTonemapNames[] = {"Off", "ACES"};
constexpr const char* kFilterNames[] = {"N64ThreePoint", "ModernBilinear", "Nearest"};
constexpr const char* kAnisotropyNames[] = {"Off", "4x", "8x", "16x"};
constexpr const char* kUpscaleNames[] = {"Original", "ScaledOnly", "All"};
constexpr const char* kViNames[] = {"Linear", "PixelAA", "Nearest"};
constexpr const char* kHudStyleNames[] = {"Classic", "Modern", "Minimal", "Off"};
constexpr const char* kHudUnitNames[] = {"KMH", "MPH"};
constexpr const char* kOverlayNames[] = {"Off", "Minimal", "Detailed", "Graph"};
constexpr const char* kCornerNames[] = {"TopLeft", "TopRight", "BottomLeft", "BottomRight"};
constexpr const char* kDrsTargetNames[] = {"Display", "60", "120", "Manual"};
constexpr const char* kCraftLightingNames[] = {"Off", "Standard", "Reflective"};
constexpr const char* kFxNames[] = {"Original", "Enhanced", "High"};
constexpr const char* kHazeNames[] = {"Original", "Subtle", "Cinematic", "Off"};

const Description kDescriptions[] = {
    {"camera_base_fov", "AERO_CAMERA_BASE_FOV", kEnhancements, kReal, 60, 110, 80, nullptr, 80, 80},
    {"camera_dynamic_fov", "AERO_CAMERA_DYNAMIC_FOV", kEnhancements, kToggle, 0, 1, 0, nullptr, 0, 1},
    {"camera_dynamic_fov_strength", "AERO_CAMERA_DYNAMIC_FOV_STRENGTH", kEnhancements, kWhole, 0, 100, 70, nullptr,
     kFree, 70},
    {"camera_shake_strength", "AERO_CAMERA_SHAKE", kEnhancements, kWhole, 0, 100, 0, nullptr, 0, 40},
    {"camera_chase_distance", "AERO_CAMERA_CHASE_DISTANCE", kEnhancements, kReal, 0.7f, 1.4f, 1, nullptr, 1, 1},
    {"camera_chase_height", "AERO_CAMERA_CHASE_HEIGHT", kEnhancements, kReal, -1, 2, 0, nullptr, 0, 0},
    {"camera_bank_follow", "AERO_CAMERA_BANK_FOLLOW", kEnhancements, kWhole, 0, 100, 0, nullptr, 0, 35},
    {"camera_ultrawide_fov_scaling", "AERO_CAMERA_ULTRAWIDE_FOV", kEnhancements, kToggle, 0, 1, 0, nullptr, 0, 1},
    {"skip_qualifying", "AERO_SKIP_QUALIFYING", kEnhancements, kChoice, 0, 3, 0, kSkipNames, 0, 2},
    {"pause_on_menu", "AERO_PAUSE_ON_MENU", kEnhancements, kToggle, 0, 1, 0, nullptr, 0, 1},
    {"quick_restart", "AERO_QUICK_RESTART", kEnhancements, kToggle, 0, 1, 0, nullptr, 0, 1},
    {"custom_lap_count", "AERO_CUSTOM_LAP_COUNT", kEnhancements, kWhole, 0, 20, 0, nullptr, 0, kFree},
    {"mirror_mode", "AERO_MIRROR_MODE", kEnhancements, kToggle, 0, 1, 0, nullptr, 0, kFree},
    {"unlock_all_content", "AERO_UNLOCK_ALL", kEnhancements, kToggle, 0, 1, 0, nullptr, 0, kFree},
    {"volume_music", "AERO_VOLUME_MUSIC", kEnhancements, kWhole, 0, 100, 100, nullptr, kFree, kFree},
    {"volume_sfx", "AERO_VOLUME_SFX", kEnhancements, kWhole, 0, 100, 100, nullptr, kFree, kFree},
    {"volume_engine", "AERO_VOLUME_ENGINE", kEnhancements, kWhole, 0, 100, 100, nullptr, kFree, kFree},
    {"volume_announcer", "AERO_VOLUME_ANNOUNCER", kEnhancements, kWhole, 0, 100, 100, nullptr, kFree, kFree},
    {"music_crossfade_ms", "AERO_MUSIC_CROSSFADE_MS", kEnhancements, kWhole, 250, 500, 400, nullptr, kFree, kFree},
    {"analog_triggers", "AERO_ANALOG_TRIGGERS", kEnhancements, kToggle, 0, 1, 0, nullptr, 0, kFree},
    {"auto_accelerate_p1", "AERO_AUTO_ACCELERATE_P1", kEnhancements, kToggle, 0, 1, 0, nullptr, 0, kFree},
    {"auto_accelerate_p2", "AERO_AUTO_ACCELERATE_P2", kEnhancements, kToggle, 0, 1, 0, nullptr, 0, kFree},
    {"flight_coach", "AERO_FLIGHT_COACH", kEnhancements, kChoice, 0, 2, 0, kCoachNames, 0, 1},
    {"flight_coach_learned", "AERO_FLIGHT_COACH_LEARNED", kEnhancements, kWhole, 0, 15, 0, nullptr, kFree, kFree},
    {"post_process_preset", "AERO_POST_PROCESS", kGraphics, kChoice, 0, 4, 0, kPostNames, 0, 2},
    {"bloom_intensity", "AERO_BLOOM_INTENSITY", kGraphics, kWhole, 0, 100, 45, nullptr, kFree, kFree},
    {"speed_blur_strength", "AERO_SPEED_BLUR", kGraphics, kWhole, 0, 100, 40, nullptr, kFree, kFree},
    {"tonemap_mode", "AERO_TONEMAP", kGraphics, kChoice, 0, 1, 1, kTonemapNames, kFree, kFree},
    {"vignette_strength", "AERO_VIGNETTE", kGraphics, kWhole, 0, 100, 25, nullptr, kFree, kFree},
    {"texture_filtering", "AERO_TEXTURE_FILTERING", kGraphics, kChoice, 0, 2, 0, kFilterNames, 0, 1},
    {"anisotropic_filtering", "AERO_ANISOTROPIC_FILTERING", kGraphics, kChoice, 0, 3, 3, kAnisotropyNames, 0, 3},
    {"upscale_2d", "AERO_UPSCALE_2D", kGraphics, kChoice, 0, 2, 1, kUpscaleNames, 1, 2},
    {"vi_filtering", "AERO_VI_FILTERING", kGraphics, kChoice, 0, 2, 1, kViNames, kFree, kFree},
    {"atmospheric_haze", "AERO_ATMOSPHERIC_HAZE", kGraphics, kChoice, 0, 3, 0, kHazeNames, 0, 1},
    {"hud_style", "AERO_HUD_STYLE", kEnhancements, kChoice, 0, 3, 0, kHudStyleNames, 0, 1},
    {"hud_speed_unit", "AERO_HUD_SPEED_UNIT", kEnhancements, kChoice, 0, 1, 0, kHudUnitNames, kFree, kFree},
    {"hud_scale", "AERO_HUD_SCALE", kEnhancements, kWhole, 50, 150, 100, nullptr, kFree, kFree},
    {"hud_opacity", "AERO_HUD_OPACITY", kEnhancements, kWhole, 20, 100, 100, nullptr, kFree, kFree},
    {"hud_show_splits", "AERO_HUD_SHOW_SPLITS", kEnhancements, kToggle, 0, 1, 1, nullptr, kFree, kFree},
    {"perf_overlay", "AERO_PERF_OVERLAY", kGraphics, kChoice, 0, 3, 0, kOverlayNames, kFree, kFree},
    {"perf_overlay_corner", "AERO_PERF_OVERLAY_CORNER", kGraphics, kChoice, 0, 3, 1, kCornerNames, kFree, kFree},
    {"drs_enabled", "AERO_DRS", kGraphics, kToggle, 0, 1, 0, nullptr, 0, kFree},
    {"drs_target_fps", "AERO_DRS_TARGET_FPS", kGraphics, kChoice, 0, 3, 0, kDrsTargetNames, kFree, kFree},
    {"drs_manual_fps", "AERO_DRS_MANUAL_FPS", kGraphics, kWhole, 30, 360, 60, nullptr, kFree, kFree},
    {"drs_min_scale", "AERO_DRS_MIN_SCALE", kGraphics, kReal, 0.5f, 1, 0.6f, nullptr, kFree, kFree},
    {"drs_max_scale", "AERO_DRS_MAX_SCALE", kGraphics, kReal, 0.75f, 2, 1, nullptr, kFree, kFree},
    {"enhanced_craft_lighting", "AERO_CRAFT_LIGHTING", kGraphics, kChoice, 0, 2, 0, kCraftLightingNames, 0, 2},
    {"fx_quality", "AERO_FX_QUALITY", kGraphics, kChoice, 0, 2, 0, kFxNames, 0, 2},
};
static_assert(std::size(kDescriptions) == AERO_SETTING_COUNT);

const float kNotForced = std::numeric_limits<float>::quiet_NaN();

struct Values {
    std::array<std::atomic<float>, AERO_SETTING_COUNT> items;
    std::array<std::atomic<float>, AERO_SETTING_COUNT> forced;
    std::atomic<RunPreset> run;
    Values() { restore(); }
    void restore();
};

Values& values() {
    static Values instance;
    return instance;
}

std::atomic_uint32_t g_revision{1};

bool same_text(std::string_view left, std::string_view right) {
    return std::equal(left.begin(), left.end(), right.begin(), right.end(), [](unsigned char a, unsigned char b) {
        return std::tolower(a) == std::tolower(b);
    });
}

const char* environment(const char* name) {
    const char* value = std::getenv(name);
    return value != nullptr && value[0] != '\0' ? value : nullptr;
}

RunPreset environment_preset() {
    const char* text = environment("AERO_EXPERIENCE_PRESET");
    if (text == nullptr) return RunPreset::None;
    if (same_text(text, "authentic")) return RunPreset::Authentic;
    return same_text(text, "modern") ? RunPreset::Modern : RunPreset::None;
}

std::optional<float> forced_value(AeroSetting setting, RunPreset run) {
    const Description& description = kDescriptions[setting];
    if (const char* text = environment(description.env)) {
        if (setting == AERO_SETTING_POST_PROCESS_PRESET && std::string_view(text) == "1") return POST_PROCESS_MODERN;
        if (const auto value = parse(setting, text)) return value;
    }
    if (run == RunPreset::Authentic) return description.authentic;
    return run == RunPreset::Modern ? description.modern : std::nullopt;
}

void Values::restore() {
    const RunPreset preset = environment_preset();
    run.store(preset);
    for (int i = 0; i < AERO_SETTING_COUNT; ++i) {
        items[i].store(kDescriptions[i].initial);
        forced[i].store(forced_value(AeroSetting(i), preset).value_or(kNotForced));
    }
}

}

const Description& describe(AeroSetting setting) { return kDescriptions[setting]; }

std::optional<float> sanitize(AeroSetting setting, float value) {
    const Description& description = kDescriptions[setting];
    if (!std::isfinite(value)) return std::nullopt;
    if (description.kind == Kind::Choice || description.kind == Kind::Toggle) {
        if (value != std::floor(value) || value < description.minimum || value > description.maximum) {
            return std::nullopt;
        }
        return value;
    }
    const float bounded = std::clamp(value, description.minimum, description.maximum);
    return description.kind == Kind::Whole ? std::round(bounded) : bounded;
}

std::optional<float> parse(AeroSetting setting, std::string_view text) {
    const Description& description = kDescriptions[setting];
    if (description.kind == Kind::Choice) {
        for (int i = 0; i <= int(description.maximum); ++i) {
            if (same_text(text, description.names[i])) return float(i);
        }
    } else if (description.kind == Kind::Toggle) {
        for (const char* word : {"true", "on"}) if (same_text(text, word)) return 1.0f;
        for (const char* word : {"false", "off"}) if (same_text(text, word)) return 0.0f;
    }
    const std::string number(text);
    char* end = nullptr;
    const float value = std::strtof(number.c_str(), &end);
    if (end == number.c_str() || *end != '\0') return std::nullopt;
    return sanitize(setting, value);
}

const char* choice_name(AeroSetting setting, float value) {
    const Description& description = kDescriptions[setting];
    if (description.names == nullptr || !sanitize(setting, value)) return "";
    return description.names[int(value)];
}

float stored(AeroSetting setting) { return values().items[setting].load(std::memory_order_relaxed); }

bool store(AeroSetting setting, float value) {
    const auto accepted = sanitize(setting, value);
    if (!accepted) return false;
    values().items[setting].store(*accepted, std::memory_order_relaxed);
    g_revision.fetch_add(1, std::memory_order_release);
    return true;
}

void reset() {
    values().restore();
    g_revision.fetch_add(1, std::memory_order_release);
}

bool overridden(AeroSetting setting) { return !std::isnan(values().forced[setting].load(std::memory_order_relaxed)); }

RunPreset run_preset() { return values().run.load(std::memory_order_relaxed); }

uint32_t revision() { return g_revision.load(std::memory_order_acquire); }

}

extern "C" float aero_setting(AeroSetting setting) {
    using namespace aero::options;
    if (setting < 0 || setting >= AERO_SETTING_COUNT) return 0.0f;
    const float forced = values().forced[setting].load(std::memory_order_relaxed);
    return std::isnan(forced) ? stored(setting) : forced;
}

extern "C" int aero_setting_int(AeroSetting setting) { return int(aero_setting(setting)); }

extern "C" void aero_settings_reload(void) { aero::options::reset(); }

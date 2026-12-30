#include "aero_experience.h"

#include <algorithm>

#include "aero_config.h"

namespace aero::config {
namespace {

using namespace ultramodern::renderer;

bool same_picture(const GraphicsConfig& left, const GraphicsConfig& right, Antialiasing maximum) {
    return left.res_option == right.res_option && left.ar_option == right.ar_option &&
           left.hr_option == right.hr_option &&
           std::min(left.msaa_option, maximum) == std::min(right.msaa_option, maximum) &&
           left.rr_option == right.rr_option && left.hpfb_option == right.hpfb_option &&
           (left.res_option == Resolution::Auto || left.ds_option == right.ds_option);
}

void apply_authentic_picture(GraphicsConfig& graphics) {
    graphics.res_option = Resolution::Original;
    graphics.ds_option = 1;
    graphics.ar_option = AspectRatio::Original;
    graphics.hr_option = HUDRatioMode::Original;
    graphics.msaa_option = Antialiasing::None;
    graphics.rr_option = RefreshRate::Original;
    graphics.hpfb_option = HighPrecisionFramebuffer::Off;
}

void apply_modern_picture(GraphicsConfig& graphics, Antialiasing maximum) {
    graphics.res_option = Resolution::Auto;
    graphics.ar_option = AspectRatio::Expand;
    graphics.hr_option = HUDRatioMode::Clamp16x9;
    graphics.msaa_option = std::min(Antialiasing::MSAA4X, maximum);
    graphics.rr_option = RefreshRate::Display;
    graphics.hpfb_option = HighPrecisionFramebuffer::Auto;
}

bool matches(const ExperienceState& state, ExperiencePreset preset, Antialiasing maximum) {
    const ExperienceState expected = with_preset(state, preset, maximum);
    return same_picture(state.graphics, expected.graphics, maximum) && state.full_track == expected.full_track &&
           state.draw_distance_scale == expected.draw_distance_scale &&
           state.force_full_lod == expected.force_full_lod && state.simulation_rate == expected.simulation_rate &&
           state.easy_turbo == expected.easy_turbo && state.easy_turbo_player2 == expected.easy_turbo_player2 &&
           state.settings == expected.settings && state.music_pack == expected.music_pack;
}

}

ExperienceState with_preset(ExperienceState state, ExperiencePreset preset, Antialiasing maximum) {
    if (preset == ExperiencePreset::Custom) return state;
    const bool authentic = preset == ExperiencePreset::Authentic1997;
    if (authentic) {
        apply_authentic_picture(state.graphics);
        state.easy_turbo = false;
        state.easy_turbo_player2 = false;
        state.music_pack.clear();
    } else {
        apply_modern_picture(state.graphics, maximum);
    }
    state.full_track = !authentic;
    state.draw_distance_scale = authentic ? 1.0f : 100.0f;
    state.force_full_lod = !authentic;
    state.simulation_rate = authentic ? kRetailSimulationRate : 60;
    for (int i = 0; i < AERO_SETTING_COUNT; ++i) {
        const auto& description = aero::options::describe(AeroSetting(i));
        if (const auto value = authentic ? description.authentic : description.modern) state.settings[i] = *value;
    }
    return state;
}

ExperiencePreset detect_experience_preset(const ExperienceState& state, Antialiasing maximum) {
    for (auto preset : {ExperiencePreset::Authentic1997, ExperiencePreset::Modern2026}) {
        if (matches(state, preset, maximum)) return preset;
    }
    return ExperiencePreset::Custom;
}

ExperiencePreset current_experience_preset() {
    switch (aero::options::run_preset()) {
        case aero::options::RunPreset::Authentic: return ExperiencePreset::Authentic1997;
        case aero::options::RunPreset::Modern: return ExperiencePreset::Modern2026;
        default: return detect_experience_preset(experience_state(), max_antialiasing());
    }
}

bool experience_preset_locked() { return aero::options::run_preset() != aero::options::RunPreset::None; }

void reset_to_preset(ExperiencePreset preset) {
    if (preset == ExperiencePreset::Custom || experience_preset_locked()) return;
    apply_experience_state(with_preset(experience_state(), preset, max_antialiasing()));
}

}

#ifndef AERO_EXPERIENCE_H
#define AERO_EXPERIENCE_H

#include <array>
#include <string>

#include "ultramodern/config.hpp"
#include "aero_settings.h"

namespace aero::config {

enum class ExperiencePreset { Authentic1997, Modern2026, Custom };

struct ExperienceState {
    ultramodern::renderer::GraphicsConfig graphics;
    bool full_track;
    float draw_distance_scale;
    bool force_full_lod;
    int simulation_rate;
    bool easy_turbo;
    bool easy_turbo_player2;
    std::array<float, AERO_SETTING_COUNT> settings;
    std::string music_pack;
};

ExperienceState with_preset(ExperienceState state, ExperiencePreset preset,
                            ultramodern::renderer::Antialiasing maximum);
ExperiencePreset detect_experience_preset(const ExperienceState& state,
                                          ultramodern::renderer::Antialiasing maximum);

ExperiencePreset current_experience_preset();
bool experience_preset_locked();
void reset_to_preset(ExperiencePreset preset);

}

#endif

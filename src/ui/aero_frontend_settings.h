#pragma once
#include <functional>
#include <string>

#include "aero_experience.h"

namespace aero::menu {
void create_settings();
void refresh_settings();
void reload_soundtrack(const std::string& previous);
void refresh_motion_settings();
void set_display_refresh_rate(int refresh_rate);
std::string experience_summary(aero::config::ExperiencePreset current);
void enqueue(std::function<void()> action);
}

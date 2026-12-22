#pragma once
#include <functional>

namespace aero::menu {
void create_settings();
void refresh_settings();
void refresh_motion_settings();
void set_display_refresh_rate(int refresh_rate);
void enqueue(std::function<void()> action);
}

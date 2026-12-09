#pragma once
#include <cstdint>
#include <SDL.h>

namespace aero::android {
bool initialize();
[[noreturn]] void startup_error(const char* message);
void notify_event(const SDL_Event& event);
void flush_stores();
void controller_back();
void sample_touch(uint16_t& buttons, int& x, int& y);
}

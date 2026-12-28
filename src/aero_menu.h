#ifndef AERO_MENU_H
#define AERO_MENU_H

#include <functional>

union SDL_Event;
struct SDL_Window;

namespace aero::menu {

void attach(SDL_Window* window);
bool handle_event(const SDL_Event& event);
void toggle();
void report_mod_load_error(const char* message);
bool captures_input();
void update();
void shutdown();
void run_input_update(const std::function<void()>& update);
void apply_window_settings();
void toggle_fullscreen();

}

#endif

#pragma once
#include <SDL.h>
#include "aero_gyro.h"

namespace aero::gyro {
void notify_event(const SDL_Event& event);
void suspend(bool background);
void update();
float steering(int player);
void calibrate(int player);
bool available(int player);
const char* description(int player);
const char* status_label(int player);
void shutdown();
}

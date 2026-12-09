#pragma once
#include <cstdint>

namespace aero::haptics {
struct Motors { uint16_t low, high; };
struct Settings {
    int strength = 100;
    bool collision_enabled = true;
    int collision_strength = 100;
    bool turbo_enabled = true;
    int turbo_strength = 100;
    bool operator==(const Settings&) const = default;
};
void configure(bool enabled, bool turbo = true);
void motor(bool on, int player = 0);
void stop_player(int player);
Motors sample(int player = 0, Settings settings = {});
void stop();
}

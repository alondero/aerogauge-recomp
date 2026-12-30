#pragma once

#include <array>
#include <cstddef>

namespace aero::cheats {
enum class Cheat { InfiniteDamage, AlwaysFirstPosition, Count };
struct Description {
    Cheat cheat;
    const char* id;
    const char* name;
    const char* description;
};
inline constexpr std::array<Description, static_cast<std::size_t>(Cheat::Count)> catalog{{
    {Cheat::InfiniteDamage, "infinite_damage", "No damage: Player 1",
     "Player 1's craft takes no damage. This does not bring back a craft that is already destroyed."},
    {Cheat::AlwaysFirstPosition, "always_first_position", "Always in first place: Player 1",
     "Player 1 is placed first throughout the race. You still have to finish. Wins earned this way can be saved to "
     "your progress."},
}};

bool enabled(Cheat cheat);
void set_enabled(Cheat cheat, bool value);
}

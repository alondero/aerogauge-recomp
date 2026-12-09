#ifndef AERO_ROM_DESKTOP_H
#define AERO_ROM_DESKTOP_H

#include "aero_rom_startup.h"

namespace recomp { struct GameEntry; }

namespace aero::rom {
Selection select_startup_rom(const std::optional<std::filesystem::path>& explicit_path,
                             const recomp::GameEntry& usa,
                             const recomp::GameEntry* japan,
                             bool interactive,
                             const std::optional<std::filesystem::path>& executable_dir = {});
}
#endif

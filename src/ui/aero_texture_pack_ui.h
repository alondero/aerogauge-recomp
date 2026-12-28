// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

namespace recompui {
struct BuiltinMod;
}

namespace aero::menu {

std::vector<recompui::BuiltinMod> texture_pack_entries();
void tick_texture_packs();
void shutdown_texture_packs();

}

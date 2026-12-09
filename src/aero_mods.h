#ifndef AERO_MODS_H
#define AERO_MODS_H

#include <filesystem>
#include <optional>
#include <vector>

namespace aero::mods {

inline constexpr char game_id[] = "aerogauge";
inline constexpr char japan_game_id[] = "aerogauge.jp.rev_a";
inline constexpr char texture_pack_container_extension[] = "rtz";

void register_content();
void discard_failed_load();

std::optional<std::vector<std::filesystem::path>> take_texture_pack_update();

}

#endif

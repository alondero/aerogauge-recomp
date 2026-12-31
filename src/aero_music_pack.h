#ifndef AERO_MUSIC_PACK_H
#define AERO_MUSIC_PACK_H

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aero::music {

inline constexpr char kManifestName[] = "music_pack.json";

struct Track {
    std::filesystem::path file;
    double loop_start_ms = 0.0;
    std::optional<double> loop_end_ms;
    float gain_db = 0.0f;
    bool loop = true;
};

struct Pack {
    std::string id;
    std::string name;
    std::string author;
    std::map<uint32_t, Track> tracks;
};

const char* song_name(uint32_t song);
std::optional<uint32_t> find_song(std::string_view name);
bool is_final_lap(uint32_t song);

std::optional<Pack> read_pack(const std::filesystem::path& directory, std::string& error);
std::vector<Pack> find_packs(const std::vector<std::filesystem::path>& roots);

}

#endif

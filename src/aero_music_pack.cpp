#include "aero_music_pack.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <fstream>
#include <stdexcept>

#include "aero_log.h"
#include "aero_paths.h"
#include "aero_sound_numbers.h"
#include "json/json.hpp"

namespace aero::music {
namespace {

constexpr int kSchema = 1;
constexpr double kQuietestGain = -60.0;
constexpr double kLoudestGain = 12.0;
constexpr std::string_view kSongPrefix = "SONG_";
constexpr std::string_view kFinalLapSuffix = "_FINAL_LAP";

constexpr std::array<const char*, SONG_COUNT> kSongNames = [] {
    std::array<const char*, SONG_COUNT> names{};
#define SONG(name) names[SONG_##name] = #name
    SONG(FLAME_YOUR_PAINS);
    SONG(LIBERATED_MIND);
    SONG(AFTER_THE_AERO);
    SONG(MAGIC_MAKER);
    SONG(PRIDE_AT_SPEED);
    SONG(PRIDE_AT_SPEED_FINAL_LAP);
    SONG(REACHING_HORIZONS);
    SONG(REACHING_HORIZONS_FINAL_LAP);
    SONG(LEASHED_AEROFORCE);
    SONG(LEASHED_AEROFORCE_FINAL_LAP);
    SONG(CITY_2065);
    SONG(CITY_2065_FINAL_LAP);
    SONG(LAST_TREASON);
    SONG(LAST_TREASON_FINAL_LAP);
    SONG(RUSHING_WIND);
    SONG(RUSHING_WIND_FINAL_LAP);
    SONG(LUST_TO_WIN);
    SONG(ENGRAVE);
    SONG(JOIN_HANDS);
    SONG(SONIC_PRICES);
    SONG(LEAN_ON_INSTINCTS);
    SONG(GRAND_PRIX);
    SONG(RACE_START);
    SONG(GOAL_IN);
    SONG(RETIRE);
    SONG(GAME_OVER);
#undef SONG
    return names;
}();

bool is_jingle(uint32_t song) {
    return song == SONG_GRAND_PRIX || song == SONG_RACE_START || song == SONG_GOAL_IN || song == SONG_RETIRE ||
           song == SONG_GAME_OVER;
}

double bounded_number(const nlohmann::json& entry, const char* key, double fallback, double low, double high) {
    const auto found = entry.find(key);
    if (found == entry.end()) return fallback;
    const double value = found->is_number() ? found->get<double>() : std::nan("");
    if (!(value >= low && value <= high)) throw std::runtime_error(std::string(key) + " is out of range");
    return value;
}

std::filesystem::path track_file(const std::filesystem::path& directory, const std::string& name) {
    const auto relative = paths::from_utf8(name);
    if (!relative || relative->is_absolute() || relative->has_root_name() || relative->has_root_directory())
        throw std::runtime_error("track files must be relative paths");
    for (const auto& part : *relative)
        if (part == "..") throw std::runtime_error("track files must stay inside the pack");
    return directory / *relative;
}

Track read_track(const std::filesystem::path& directory, uint32_t song, const nlohmann::json& entry) {
    constexpr double kLongestTrackMs = 24.0 * 60.0 * 60.0 * 1000.0;
    Track track;
    track.loop = !is_jingle(song);
    if (entry.is_string()) {
        track.file = track_file(directory, entry.get<std::string>());
        return track;
    }
    track.file = track_file(directory, entry.at("file").get<std::string>());
    track.loop = entry.value("loop", track.loop);
    track.gain_db = float(bounded_number(entry, "gain_db", 0.0, kQuietestGain, kLoudestGain));
    track.loop_start_ms = bounded_number(entry, "loop_start_ms", 0.0, 0.0, kLongestTrackMs);
    if (entry.contains("loop_end_ms")) {
        track.loop_end_ms = bounded_number(entry, "loop_end_ms", 0.0, 0.0, kLongestTrackMs);
        if (*track.loop_end_ms <= track.loop_start_ms) throw std::runtime_error("loop_end_ms must follow loop_start_ms");
    }
    return track;
}

}

const char* song_name(uint32_t song) {
    return song < kSongNames.size() ? kSongNames[song] : "unknown";
}

std::optional<uint32_t> find_song(std::string_view name) {
    uint32_t number = 0;
    const auto [end, error] = std::from_chars(name.data(), name.data() + name.size(), number);
    if (error == std::errc{} && end == name.data() + name.size()) {
        if (number < SONG_COUNT) return number;
        return std::nullopt;
    }
    std::string upper(name);
    std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return char(std::toupper(c)); });
    if (upper.starts_with(kSongPrefix)) upper.erase(0, kSongPrefix.size());
    const auto found = std::find(kSongNames.begin(), kSongNames.end(), upper);
    if (found == kSongNames.end()) return std::nullopt;
    return uint32_t(found - kSongNames.begin());
}

bool is_final_lap(uint32_t song) {
    return std::string_view(song_name(song)).ends_with(kFinalLapSuffix);
}

std::optional<Pack> read_pack(const std::filesystem::path& directory, std::string& error) {
    try {
        std::ifstream file(directory / kManifestName, std::ios::binary);
        if (!file) throw std::runtime_error("the manifest cannot be opened");
        const nlohmann::json manifest = nlohmann::json::parse(file);
        if (manifest.value("schema", 0) != kSchema) throw std::runtime_error("schema must be 1");
        Pack pack;
        const auto folder = directory.filename().u8string();
        pack.id = manifest.value("id", std::string(folder.begin(), folder.end()));
        if (pack.id.empty()) throw std::runtime_error("the pack has no id");
        pack.name = manifest.value("name", pack.id);
        pack.author = manifest.value("author", std::string());
        const auto& tracks = manifest.at("tracks");
        if (!tracks.is_object()) throw std::runtime_error("tracks must be an object");
        for (const auto& [name, entry] : tracks.items()) {
            const auto song = find_song(name);
            if (!song) throw std::runtime_error("unknown song " + name);
            pack.tracks[*song] = read_track(directory, *song, entry);
        }
        if (pack.tracks.empty()) throw std::runtime_error("the pack has no tracks");
        return pack;
    } catch (const std::exception& e) {
        error = e.what();
        return std::nullopt;
    }
}

std::vector<Pack> find_packs(const std::vector<std::filesystem::path>& roots) {
    std::vector<Pack> packs;
    for (const auto& root : roots) {
        std::error_code ec;
        for (std::filesystem::directory_iterator entry(root, ec), end; !ec && entry != end; entry.increment(ec)) {
            std::error_code entry_error;
            if (!std::filesystem::exists(entry->path() / kManifestName, entry_error)) continue;
            std::string error;
            auto pack = read_pack(entry->path(), error);
            if (!pack) {
                AERO_LOG_WARN("music", "ignored music pack %s: %s\n", entry->path().string().c_str(), error.c_str());
                continue;
            }
            const bool duplicate = std::any_of(packs.begin(), packs.end(), [&](const Pack& p) { return p.id == pack->id; });
            if (duplicate) AERO_LOG_WARN("music", "ignored a second music pack with id %s\n", pack->id.c_str());
            else packs.push_back(std::move(*pack));
        }
    }
    std::sort(packs.begin(), packs.end(), [](const Pack& a, const Pack& b) { return a.name < b.name; });
    return packs;
}

}

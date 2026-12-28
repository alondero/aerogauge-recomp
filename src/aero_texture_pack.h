// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef AERO_TEXTURE_PACK_H
#define AERO_TEXTURE_PACK_H

#include "aero_http.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace aero::texture_pack {

struct Pack {
    const char* mod_id;
    const char* file_name;
};
inline constexpr Pack hd{"aerogauge-rt64-hd", "aerogauge-rt64-hd.rtz"};
inline constexpr Pack hd_text{"aerogauge-rt64-hd-text", "aerogauge-rt64-hd-text.rtz"};
inline constexpr char releases_page[] = "https://github.com/alondero/aerogauge-recomp/releases";

struct Release {
    std::string tag;
    std::string url;
    std::uint64_t size = 0;
    std::string sha256;
};

using Stop = std::function<bool()>;

std::optional<Release> newest_release(std::string_view json, std::string_view file_name);

std::string file_sha256(const std::filesystem::path& path, const Stop& stop = {});

enum class Outcome { Failed, Cancelled, UpToDate, Downloaded };
struct Result {
    Outcome outcome = Outcome::Failed;
    std::string error;
};
using Transport = std::function<http::Response(const http::Request&)>;
using Progress = std::function<void(std::uint64_t received, std::uint64_t total)>;

Result fetch(std::string_view file_name, const std::filesystem::path& installed,
             const std::filesystem::path& staging,
             const std::string& user_agent, const Transport& transport, const Stop& stop,
             const Progress& progress);

bool replace_file(const std::filesystem::path& source, const std::filesystem::path& destination,
                  std::string& error);

std::filesystem::path pending_path(const std::filesystem::path& installed);
void apply_pending(const std::filesystem::path& mods_directory);

}

#endif

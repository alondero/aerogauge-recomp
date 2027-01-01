#ifndef AERO_PATHS_H
#define AERO_PATHS_H

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace aero {
namespace paths {

inline constexpr const char* kAppFolderName = "AeroGaugeRecomp";

inline std::optional<std::filesystem::path> from_utf8(std::string_view path) {
    if (path.empty()) return std::nullopt;
    try {
        return std::filesystem::path(std::u8string(
            reinterpret_cast<const char8_t*>(path.data()), path.size()));
    }
    catch (const std::exception&) {
        return std::nullopt;
    }
}

inline std::optional<std::filesystem::path>& data_root_override_storage() {
    static std::optional<std::filesystem::path> value;
    return value;
}

inline std::optional<std::filesystem::path>& executable_dir_storage() {
    static std::optional<std::filesystem::path> value;
    return value;
}

inline void configure_data_root(std::optional<std::filesystem::path> data_override,
                                std::optional<std::filesystem::path> executable_dir) {
    data_root_override_storage() = std::move(data_override);
    executable_dir_storage() = std::move(executable_dir);
}

inline std::filesystem::path app_data_dir() {
    if (const auto& override_dir = data_root_override_storage(); override_dir && !override_dir->empty()) {
        return *override_dir;
    }
#if defined(__ANDROID__)
    if (const char* storage = std::getenv("AERO_ANDROID_DATA_DIR")) {
        return std::filesystem::path{storage} / kAppFolderName;
    }
#endif
    std::error_code ec;
    if (const auto& executable_dir = executable_dir_storage();
        executable_dir && std::filesystem::exists(*executable_dir / "portable.txt", ec)) {
        return *executable_dir / "recompdata";
    }
#if defined(_WIN32)
    if (const char* localappdata = std::getenv("LOCALAPPDATA")) {
        return std::filesystem::path{localappdata} / kAppFolderName;
    }
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME")) {
        return std::filesystem::path{xdg} / kAppFolderName;
    }
    if (const char* home = std::getenv("HOME")) {
        return std::filesystem::path{home} / ".config" / kAppFolderName;
    }
#endif
    return std::filesystem::current_path();
}

inline std::filesystem::path log_dir() {
    return app_data_dir() / "logs";
}

inline std::filesystem::path shader_cache_dir() {
    return app_data_dir() / "cache";
}

inline std::filesystem::path crash_dir() {
    return app_data_dir() / "crashes";
}

struct RendererStorage {
    const char* app_id;
    bool detect_data_path;
    std::filesystem::path data_path;
};

inline RendererStorage renderer_storage() {
    return {kAppFolderName, false, app_data_dir()};
}

}
}

#endif

#ifndef AERO_CLI_H
#define AERO_CLI_H

#include <cstring>
#include <optional>
#include <string>

// Command-line vocabulary shared by the port and the logger. The parser is
// deliberately small and dependency-free so host tests can pin launcher
// behavior without SDL, a renderer, or a ROM.
namespace aero::cli {

struct Options {
    std::optional<std::string> rom_path;
    std::optional<std::string> data_path;
    bool no_update_check = false;
    std::string error;
};

enum class DataSource {
    CommandLine,
    LauncherEnvironment,
};

struct DataOverride {
    std::string path;
    DataSource source;
};

inline bool separate_value_option(const char* arg) {
    return arg != nullptr &&
        (std::strcmp(arg, "--log-level") == 0 ||
         std::strcmp(arg, "--rom") == 0 ||
         std::strcmp(arg, "--game") == 0 ||
         std::strcmp(arg, "--data") == 0);
}

inline bool starts_with(const char* text, const char* prefix) {
    return text != nullptr && prefix != nullptr &&
        std::strncmp(text, prefix, std::strlen(prefix)) == 0;
}

inline std::string equals_value(const char* arg, const char* name) {
    const std::string prefix = std::string(name) + "=";
    if (!starts_with(arg, prefix.c_str())) return {};
    return arg + prefix.size();
}

// Repeated path options use the last value, matching ordinary command-line
// tools. A flagged ROM path wins over the retained positional form. Unknown
// switches stay ignored for compatibility with existing diagnostic launch
// scripts; malformed switches owned by this parser are errors.
inline Options parse(int argc, char** argv) {
    Options options;
    std::optional<std::string> positional_rom;
    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        if (arg == nullptr) continue;

        if (std::strcmp(arg, "--rom") == 0 || std::strcmp(arg, "--game") == 0) {
            const char* name = arg + 2;
            if (i + 1 >= argc) {
                options.error = std::string("--") + name + " requires a path";
                return options;
            }
            const char* value = argv[++i];
            if (value == nullptr || value[0] == '\0' || value[0] == '-') {
                options.error = std::string("--") + name + " requires a path";
                return options;
            }
            options.rom_path = value;
            continue;
        }
        if (std::strcmp(arg, "--data") == 0) {
            if (i + 1 >= argc) {
                options.error = "--data requires a path";
                return options;
            }
            const char* value = argv[++i];
            if (value == nullptr || value[0] == '\0' || value[0] == '-') {
                options.error = "--data requires a path";
                return options;
            }
            options.data_path = value;
            continue;
        }

        bool matched_equals = false;
        for (const char* name : {"--rom", "--game", "--data"}) {
            if (!starts_with(arg, (std::string(name) + "=").c_str())) continue;
            matched_equals = true;
            const std::string value = equals_value(arg, name);
            if (value.empty()) {
                options.error = std::string(name) + " requires a non-empty path";
                return options;
            }
            if (std::strcmp(name, "--data") == 0) options.data_path = value;
            else options.rom_path = value;
            break;
        }
        if (matched_equals) continue;

        if (std::strcmp(arg, "--no-update-check") == 0) {
            options.no_update_check = true;
            continue;
        }
        if (std::strcmp(arg, "--log-level") == 0) {
            // The logger validates this value. Skip it here so it cannot become
            // the legacy positional ROM path when the port scans the same argv.
            if (i + 1 < argc) ++i;
            continue;
        }
        if (arg[0] != '-' && !positional_rom) positional_rom = arg;
    }
    if (!options.rom_path && positional_rom) options.rom_path = *positional_rom;
    return options;
}

// The explicit command line wins over the launcher's environment. Empty
// environment values are absent rather than a request to use the cwd.
inline std::optional<DataOverride> data_override(const Options& options,
                                                  const char* launcher_data) {
    if (options.data_path) return DataOverride{*options.data_path, DataSource::CommandLine};
    if (launcher_data != nullptr && launcher_data[0] != '\0')
        return DataOverride{launcher_data, DataSource::LauncherEnvironment};
    return std::nullopt;
}

} // namespace aero::cli

#endif

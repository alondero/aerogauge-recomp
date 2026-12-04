// Launcher command-line contract: --game/--rom select the copy non-interactively,
// --data selects the portable data root, and logging switches cannot make a
// flag value look like the legacy positional ROM argument.
#undef NDEBUG
#include "aero_cli.h"

#include <cassert>
#include <string>

int main() {
    using aero::cli::parse;

    {
        char a0[] = "game";
        char a1[] = "--rom";
        char a2[] = "roms/AeroGauge (USA).z64";
        char* args[] = {a0, a1, a2};
        const auto options = parse(3, args);
        assert(options.error.empty());
        assert(options.rom_path && *options.rom_path == "roms/AeroGauge (USA).z64");
    }
    {
        char a0[] = "game";
        char a1[] = "--game=roms/AeroGauge (Japan) (Rev A).z64";
        char* args[] = {a0, a1};
        const auto options = parse(2, args);
        assert(options.error.empty());
        assert(options.rom_path && *options.rom_path == "roms/AeroGauge (Japan) (Rev A).z64");
    }
    {
        char a0[] = "game";
        char a1[] = "--game";
        char a2[] = "roms/japan.z64";
        char* args[] = {a0, a1, a2};
        const auto options = parse(3, args);
        assert(options.error.empty());
        assert(options.rom_path && *options.rom_path == "roms/japan.z64");
    }
    {
        char a0[] = "game";
        char a1[] = "--log-level";
        char a2[] = "debug";
        char a3[] = "--data";
        char a4[] = "launcher data";
        char a5[] = "--rom";
        char a6[] = "rom.z64";
        char* args[] = {a0, a1, a2, a3, a4, a5, a6};
        const auto options = parse(7, args);
        assert(options.error.empty());
        assert(options.data_path && *options.data_path == "launcher data");
        assert(options.rom_path && *options.rom_path == "rom.z64");
    }
    {
        char a0[] = "game";
        char a1[] = "--data=portable data";
        char a2[] = "--no-update-check";
        char* args[] = {a0, a1, a2};
        const auto options = parse(3, args);
        assert(options.error.empty());
        assert(options.data_path && *options.data_path == "portable data");
        assert(options.no_update_check);
    }
    {
        char a0[] = "game";
        char a1[] = "positional.z64";
        char a2[] = "--rom=flagged.z64";
        char* args[] = {a0, a1, a2};
        const auto options = parse(3, args);
        assert(options.error.empty());
        assert(options.rom_path && *options.rom_path == "flagged.z64");
    }
    {
        char a0[] = "game";
        char a1[] = "positional.z64";
        char* args[] = {a0, a1};
        const auto options = parse(2, args);
        assert(options.error.empty());
        assert(options.rom_path && *options.rom_path == "positional.z64");
    }
    {
        char a0[] = "game";
        char a1[] = "--rom";
        char* args[] = {a0, a1};
        const auto options = parse(2, args);
        assert(options.error == "--rom requires a path");
    }
    {
        char a0[] = "game";
        char a1[] = "--data=";
        char* args[] = {a0, a1};
        const auto options = parse(2, args);
        assert(options.error == "--data requires a non-empty path");
    }
    {
        char a0[] = "game";
        char a1[] = "--unknown-option";
        char a2[] = "--no-update-check";
        char* args[] = {a0, a1, a2};
        const auto options = parse(3, args);
        assert(options.error.empty());
        assert(!options.rom_path && options.no_update_check);
    }
    {
        char a0[] = "game";
        char a1[] = "--rom";
        char a2[] = "--verbose";
        char* args[] = {a0, a1, a2};
        const auto options = parse(3, args);
        assert(options.error == "--rom requires a path");
    }
    {
        char a0[] = "game";
        char a1[] = "--data";
        char a2[] = "cli data";
        char* args[] = {a0, a1, a2};
        const auto options = parse(3, args);
        const auto override_path = aero::cli::data_override(options, "env data");
        assert(override_path && override_path->path == "cli data");
        assert(override_path->source == aero::cli::DataSource::CommandLine);
    }
    {
        char a0[] = "game";
        char* args[] = {a0};
        const auto options = parse(1, args);
        const auto override_path = aero::cli::data_override(options, "env data");
        assert(override_path && override_path->path == "env data");
        assert(override_path->source == aero::cli::DataSource::LauncherEnvironment);
        assert(!aero::cli::data_override(options, ""));
        assert(!aero::cli::data_override(options, nullptr));
    }
    return 0;
}

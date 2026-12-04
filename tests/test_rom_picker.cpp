// Exercise the real startup adapter with scripted native dialogs, without a
// desktop, ROM or runtime threads. CTest also requires stderr diagnostics for
// native-picker failures.
#undef NDEBUG
#include "aero_rom_desktop.h"
#include "librecomp/game.hpp"
#include <SDL.h>
#include <nfd.h>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace {
constexpr size_t RomSize = 8u * 1024u * 1024u;
std::filesystem::path config_path;
std::vector<std::string> prompts;
std::vector<std::string> simple_messages;
std::vector<std::filesystem::path> selected_paths;
std::filesystem::path picked_path;
bool fail_init;
bool fail_open;
bool fail_prompt;
int quit_on_prompt = 0;
int cancel_on_open = 0;
int messages = 0;
int opens = 0;
int quits = 0;

void reset_dialogs() {
    prompts.clear();
    simple_messages.clear();
    selected_paths.clear();
    picked_path.clear();
    fail_init = false;
    fail_open = false;
    fail_prompt = false;
    quit_on_prompt = 0;
    cancel_on_open = 0;
    messages = 0;
    opens = 0;
    quits = 0;
}

void write_rom_sized_file(const std::filesystem::path& path) {
    std::ofstream out(path, std::ios::binary);
    char zeros[4096] = {};
    for (int i = 0; i < 2048; ++i) out.write(zeros, sizeof(zeros));
}

struct Fixture {
    std::filesystem::path root;
    std::filesystem::path working;
    std::filesystem::path executable;
};

Fixture make_fixture(const std::filesystem::path& base, const char* name) {
    Fixture fixture{base / name, base / name / "working", base / name / "exe"};
    std::filesystem::create_directories(fixture.working);
    std::filesystem::create_directories(fixture.executable);
    return fixture;
}

std::filesystem::path utf8_path(const std::u8string& value) {
    return std::filesystem::path(value);
}

struct RunResult {
    Fixture fixture;
    aero::rom::Selection selection;
};
}

int SDLCALL SDL_ShowSimpleMessageBox(Uint32, const char*, const char* message, SDL_Window*) {
    ++messages;
    simple_messages.emplace_back(message);
    return 0;
}

int SDLCALL SDL_ShowMessageBox(const SDL_MessageBoxData* data, int* button) {
    assert(data != nullptr && button != nullptr);
    prompts.emplace_back(data->message);
    assert(data->numbuttons == 2);
    assert(std::string_view(data->buttons[0].text) == "Browse…");
    assert(std::string_view(data->buttons[1].text) == "Quit");
    if (fail_prompt) return -1;
    *button = quit_on_prompt == static_cast<int>(prompts.size()) ? 0 : 1;
    return 0;
}

nfdresult_t NFD_Init() { return fail_init ? NFD_ERROR : NFD_OKAY; }
void NFD_Quit() { ++quits; }
nfdresult_t NFD_OpenDialogU8(nfdu8char_t** out, const nfdu8filteritem_t*, nfdfiltersize_t, const nfdu8char_t*) {
    ++opens;
    if (fail_open) return NFD_ERROR;
    if (cancel_on_open == opens || picked_path.empty()) return NFD_CANCEL;
    const auto text = picked_path.u8string();
    *out = static_cast<nfdu8char_t*>(std::malloc(text.size() + 1));
    assert(*out != nullptr);
    std::memcpy(*out, text.c_str(), text.size() + 1);
    return NFD_OKAY;
}
void NFD_FreePathU8(nfdu8char_t* path) { std::free(path); }

// Runtime fixture: validation accepts only the filenames this test marks as
// valid and simulates the normalized import copy that librecomp would write.
std::filesystem::path recomp::get_config_path() { return config_path; }
std::u8string recomp::GameEntry::stored_filename() const { return game_id + u8".z64"; }
recomp::RomValidationError recomp::select_rom(const std::filesystem::path& path, const std::u8string& game_id) {
    selected_paths.push_back(path);
    const auto filename = path.filename();
    if (filename != "AeroGauge (USA).z64" && filename != std::filesystem::path(u8"valid-é.rom"))
        return recomp::RomValidationError::IncorrectRom;
    const auto destination = config_path / utf8_path(game_id + u8".z64");
    std::error_code error;
    if (!std::filesystem::copy_file(path, destination,
                                    std::filesystem::copy_options::overwrite_existing, error))
        return recomp::RomValidationError::FailedToOpen;
    return recomp::RomValidationError::Good;
}
bool recomp::load_stored_rom(const std::u8string& game_id) {
    std::error_code error;
    return std::filesystem::file_size(config_path / utf8_path(game_id + u8".z64"), error) == RomSize && !error;
}

int main(int argc, char** argv) {
    assert(argc == 2);
    const std::string_view mode = argv[1];
    const auto base = std::filesystem::temp_directory_path() /
        ("aero-picker-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directory(base);
    const auto previous = std::filesystem::current_path();
    recomp::GameEntry usa{};
    usa.game_id = u8"aerogauge.us";

    auto run = [&](const char* name, bool interactive,
                   const std::optional<std::filesystem::path>& executable_dir = std::nullopt) {
        const auto fixture = make_fixture(base, name);
        config_path = fixture.root / "config";
        std::filesystem::create_directories(config_path);
        std::filesystem::current_path(fixture.working);
        return RunResult{fixture, aero::rom::select_startup_rom({}, usa, nullptr, interactive, executable_dir)};
    };

    if (mode == "init" || mode == "open") {
        reset_dialogs();
        fail_init = mode == "init";
        fail_open = mode == "open";
        const auto result = run(mode == "init" ? "init" : "open", true);
        assert(!result.selection.region && !result.selection.cancelled);
        assert(result.selection.error == "Native ROM picker failed; pass a ROM path as the first argument.");
        assert(messages == 1); // one picker error, not a duplicate guidance box
        assert(prompts.size() == 1);
        assert(opens == (fail_init ? 0 : 1));
        assert(quits == (fail_init ? 0 : 1));
    } else if (mode == "prompt-failure") {
        reset_dialogs();
        fail_prompt = true;
        const auto result = run("prompt-failure", true);
        assert(!result.selection.region && !result.selection.cancelled);
        assert(result.selection.error == "Native ROM picker failed; pass a ROM path as the first argument.");
        assert(prompts.size() == 1 && messages == 1 && opens == 0 && quits == 0);
    } else if (mode == "quit") {
        reset_dialogs();
        quit_on_prompt = 1;
        cancel_on_open = 1;
        const auto result = run("quit", true);
        assert(!result.selection.region && result.selection.cancelled && result.selection.error.empty());
        assert(prompts.size() == 1);
        assert(prompts.front().find("The game could not find an AeroGauge ROM.") != std::string::npos);
        assert(opens == 0);
    } else if (mode == "browse-cancel") {
        reset_dialogs();
        cancel_on_open = 1;
        const auto result = run("browse-cancel", true);
        assert(!result.selection.region && result.selection.cancelled && result.selection.error.empty());
        assert(prompts.size() == 1 && opens == 1 && quits == 1);
    } else if (mode == "browse-success") {
        reset_dialogs();
        const auto fixture = make_fixture(base, "browse-success");
        config_path = fixture.root / "config";
        std::filesystem::create_directories(config_path);
        std::filesystem::current_path(fixture.working);
        picked_path = fixture.working / std::filesystem::path(u8"valid-é.rom");
        write_rom_sized_file(picked_path);
        const auto result = aero::rom::select_startup_rom({}, usa, nullptr, true);
        assert(result.region == aero::rom::Region::USA);
        assert((selected_paths == std::vector<std::filesystem::path>{picked_path}));
        assert(prompts.size() == 1 && opens == 1 && quits == 1);
        std::error_code size_error;
        assert(std::filesystem::file_size(config_path / "aerogauge.us.z64", size_error) == RomSize);
    } else if (mode == "retry-quit") {
        reset_dialogs();
        quit_on_prompt = 2;
        const auto fixture = make_fixture(base, "retry-quit");
        config_path = fixture.root / "config";
        std::filesystem::create_directories(config_path);
        std::filesystem::current_path(fixture.working);
        picked_path = fixture.working / "bad.rom";
        write_rom_sized_file(picked_path);
        const auto result = aero::rom::select_startup_rom({}, usa, nullptr, true);
        assert(!result.region && result.cancelled && result.error.empty());
        assert(prompts.size() == 2);
        assert(prompts.back().find("The selected ROM is not AeroGauge.") != std::string::npos);
        assert((selected_paths == std::vector<std::filesystem::path>{picked_path}));
        assert(opens == 1);
    } else if (mode == "exe-fallback") {
        reset_dialogs();
        const auto fixture = make_fixture(base, "exe-fallback");
        config_path = fixture.root / "config";
        std::filesystem::create_directories(config_path);
        std::filesystem::current_path(fixture.working);
        const auto rom = fixture.executable / "AeroGauge (USA).z64";
        write_rom_sized_file(rom);
        const auto result = aero::rom::select_startup_rom({}, usa, nullptr, false, fixture.executable);
        assert(result.region == aero::rom::Region::USA);
        assert((selected_paths == std::vector<std::filesystem::path>{rom}));
        assert(prompts.empty() && opens == 0);
    } else if (mode == "working-before-exe") {
        reset_dialogs();
        const auto fixture = make_fixture(base, "working-before-exe");
        config_path = fixture.root / "config";
        std::filesystem::create_directories(config_path);
        std::filesystem::current_path(fixture.working);
        const auto working_rom = fixture.working / "AeroGauge (USA).z64";
        write_rom_sized_file(working_rom);
        write_rom_sized_file(fixture.executable / "AeroGauge (USA).z64");
        const auto result = aero::rom::select_startup_rom({}, usa, nullptr, false, fixture.executable);
        assert(result.region == aero::rom::Region::USA);
        assert((selected_paths == std::vector<std::filesystem::path>{working_rom}));
    } else if (mode == "explicit-invalid-no-dialog") {
        reset_dialogs();
        const auto fixture = make_fixture(base, "explicit-invalid-no-dialog");
        config_path = fixture.root / "config";
        std::filesystem::create_directories(config_path);
        std::filesystem::current_path(fixture.working);
        const auto missing = fixture.working / "missing.rom";
        const auto result = aero::rom::select_startup_rom(missing, usa, nullptr, true);
        assert(!result.region && !result.cancelled);
        assert(result.error.find("Cannot read the ROM file") != std::string::npos);
        assert(messages == 0 && prompts.empty() && opens == 0);
    } else {
        assert(false && "unknown picker test mode");
    }

    std::filesystem::current_path(previous);
    std::error_code error;
    std::filesystem::remove_all(base, error);
}

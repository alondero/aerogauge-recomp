#undef NDEBUG
#include "aero_replay.h"
#include "aero_replay_runtime.h"

#include <cassert>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

void set_environment(const char* name, const std::string& value) {
#if defined(_WIN32)
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}

void clear_environment(const char* name) {
#if defined(_WIN32)
    _putenv_s(name, "");
#else
    unsetenv(name);
#endif
}

std::filesystem::path temp_path(const std::string& name) {
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::filesystem::temp_directory_path() /
        ("aero-replay-runtime-" + name + "-" + std::to_string(nonce) + ".jsonl");
}

void write_trace(const std::filesystem::path& path) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << "{\"type\":\"header\",\"format\":\"aero-input-trace\",\"version\":1,\"clock\":\"input-read\",\"ports\":1}\n"
              "{\"type\":\"run\",\"frames\":2,\"buttons\":32768,\"stick_x\":-30,\"stick_y\":20}\n"
              "{\"type\":\"run\",\"frames\":1,\"buttons\":16384,\"stick_x\":10,\"stick_y\":-20}\n"
              "{\"type\":\"end\",\"frames\":3}\n";
}

void clear_all() {
    clear_environment("AERO_INPUT_REPLAY");
    clear_environment("AERO_INPUT_RECORD");
    clear_environment("AERO_INPUT_EXIT_ON_END");
    clear_environment("AERO_INPUT_START_DELAY");
}

int invalid_configuration() {
    set_environment("AERO_INPUT_REPLAY", "unused");
    set_environment("AERO_INPUT_RECORD", "unused");
    const bool initialized = aero::replay_runtime::initialize_from_environment();
    const auto status = aero::replay_runtime::status();
    assert(!initialized);
    assert(status.failed);
    assert(aero::replay_runtime::should_exit());
    assert(aero::replay_runtime::terminal_reason() == "invalid_configuration");
    clear_all();
    return 0;
}

int recording() {
    const auto path = temp_path("record");
    set_environment("AERO_INPUT_RECORD", path.string());
    assert(aero::replay_runtime::initialize_from_environment());
    assert(aero::replay_runtime::status().recording);
    std::uint16_t buttons = 0x4000;
    std::int8_t stick_x = 7;
    std::int8_t stick_y = -9;
    aero::replay_runtime::input_frame_callback(buttons, stick_x, stick_y);
    aero::replay_runtime::input_frame_callback(buttons, stick_x, stick_y);
    assert(buttons == 0x4000 && stick_x == 7 && stick_y == -9);
    assert(aero::replay_runtime::finalize());
    const auto loaded = aero::replay::load_trace(path);
    assert(loaded);
    assert(loaded.trace->total_frames() == 2);
    aero::replay::InputFrame frame{};
    assert(loaded.trace->frame_at(1, frame));
    assert(frame.buttons == 0x4000 && frame.stick_x == 7 && frame.stick_y == -9);
    assert(!aero::replay_runtime::should_exit());
    std::filesystem::remove(path);
    clear_all();
    return 0;
}

int playback(const std::string& mode) {
    const auto path = temp_path("playback");
    write_trace(path);
    set_environment("AERO_INPUT_REPLAY", path.string());
    set_environment("AERO_INPUT_EXIT_ON_END", mode == "stay" ? "0" : "1");
    if (mode == "delay") set_environment("AERO_INPUT_START_DELAY", "2");
    assert(aero::replay_runtime::initialize_from_environment());
    assert(aero::replay_runtime::status().playback);
    const std::uint16_t replay_buttons[] = {0x8000, 0x8000, 0x4000};
    const std::int8_t replay_x[] = {-30, -30, 10};
    std::size_t consumed = 0;
    for (std::size_t index = 0; index < 5; ++index) {
        std::uint16_t buttons = 1;
        std::int8_t stick_x = 80;
        std::int8_t stick_y = -80;
        aero::replay_runtime::input_frame_callback(buttons, stick_x, stick_y);
        const auto status = aero::replay_runtime::status();
        if (mode == "delay" && index < 2) {
            assert(buttons == 0 && stick_x == 0 && stick_y == 0);
            assert(status.frames_consumed == 0);
            continue;
        }
        if (consumed < 3) {
            assert(buttons == replay_buttons[consumed]);
            assert(stick_x == replay_x[consumed]);
            ++consumed;
        } else {
            assert(buttons == 0 && stick_x == 0 && stick_y == 0);
        }
    }
    const auto status = aero::replay_runtime::status();
    assert(status.complete);
    assert(status.active);
    assert(!status.failed);
    assert(status.frames_consumed == 3);
    assert(status.total_frames == 3);
    assert(aero::replay_runtime::terminal_reason() == "replay_complete");
    assert(aero::replay_runtime::should_exit() == (mode != "stay"));
    std::filesystem::remove(path);
    clear_all();
    return 0;
}

}

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "unconfigured";
    if (mode == "invalid") return invalid_configuration();
    if (mode == "record") return recording();
    if (mode == "playback" || mode == "stay" || mode == "delay") return playback(mode);
    assert(mode == "unconfigured");
    assert(aero::replay_runtime::initialize_from_environment());
    const auto status = aero::replay_runtime::status();
    assert(!status.configured && !status.failed && !status.complete);
    std::uint16_t buttons = 1;
    std::int8_t stick_x = 2;
    std::int8_t stick_y = 3;
    aero::replay_runtime::input_frame_callback(buttons, stick_x, stick_y);
    assert(buttons == 1 && stick_x == 2 && stick_y == 3);
    assert(!aero::replay_runtime::should_exit());
    assert(aero::replay_runtime::finalize());
    return 0;
}

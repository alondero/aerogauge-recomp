#undef NDEBUG
#include "aero_replay.h"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

std::filesystem::path temp_path(const std::string& name) {
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::filesystem::temp_directory_path() /
        ("aero-replay-" + name + "-" + std::to_string(nonce) + ".jsonl");
}

void write_lines(const std::filesystem::path& path, const std::string& text) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << text;
}

void valid_trace_roundtrip() {
    const auto path = temp_path("valid");
    write_lines(path,
        "{\"type\":\"header\",\"format\":\"aero-input-trace\",\"version\":1,\"clock\":\"input-read\",\"ports\":1}\n"
        "{\"type\":\"run\",\"frames\":2,\"buttons\":0,\"stick_x\":0,\"stick_y\":0}\n"
        "{\"type\":\"run\",\"frames\":3,\"buttons\":32768,\"stick_x\":-80,\"stick_y\":64}\n"
        "{\"type\":\"end\",\"frames\":5}\n");
    const auto loaded = aero::replay::load_trace(path);
    assert(loaded);
    assert(loaded.trace->total_frames() == 5);
    aero::replay::InputFrame frame{};
    assert(loaded.trace->frame_at(0, frame) && frame.buttons == 0 && frame.stick_x == 0);
    assert(loaded.trace->frame_at(1, frame) && frame.buttons == 0);
    assert(loaded.trace->frame_at(2, frame) && frame.buttons == 0x8000 &&
           frame.stick_x == -80 && frame.stick_y == 64);
    assert(loaded.trace->frame_at(4, frame) && frame.buttons == 0x8000);
    assert(!loaded.trace->frame_at(5, frame));
    std::filesystem::remove(path);
}

void rejects_bad_trace_shape() {
    const auto path = temp_path("invalid");
    const std::string header =
        "{\"type\":\"header\",\"format\":\"aero-input-trace\",\"version\":1,\"clock\":\"input-read\",\"ports\":1}\n";
    const std::string run =
        "{\"type\":\"run\",\"frames\":1,\"buttons\":0,\"stick_x\":0,\"stick_y\":0}\n";
    const std::string end = "{\"type\":\"end\",\"frames\":1}\n";
    std::string wrong_clock = header;
    wrong_clock.replace(wrong_clock.find("input-read"), 10, "vi");
    const std::string cases[] = {
        "",
        header,
        header + run,
        header + run + end + run,
        header + "{\"type\":\"run\",\"frames\":1,\"buttons\":0,\"stick_x\":0,\"stick_y\":0,\"extra\":0}\n" + end,
        header + "{\"type\":\"run\",\"frames\":1,\"frames\":1,\"buttons\":0,\"stick_x\":0,\"stick_y\":0}\n" + end,
        header + "{\"type\":\"run\",\"frames\":0,\"buttons\":0,\"stick_x\":0,\"stick_y\":0}\n" + end,
        header + "{\"type\":\"run\",\"frames\":1,\"buttons\":65536,\"stick_x\":0,\"stick_y\":0}\n" + end,
        header + "{\"type\":\"run\",\"frames\":1,\"buttons\":0,\"stick_x\":81,\"stick_y\":0}\n" + end,
        header + "{\"type\":\"run\",\"frames\":2,\"buttons\":0,\"stick_x\":0,\"stick_y\":0}\n" + end,
        wrong_clock + run + end,
    };
    for (const auto& text : cases) {
        write_lines(path, text);
        const auto loaded = aero::replay::load_trace(path);
        assert(!loaded);
        assert(!loaded.error.empty());
    }
    std::filesystem::remove(path);
}

void recorder_coalesces_and_publishes() {
    const auto path = temp_path("record");
    {
        aero::replay::Recorder recorder(path);
        assert(recorder.ready());
        assert(recorder.observe({0, 0, 0}));
        assert(recorder.observe({0, 0, 0}));
        assert(recorder.observe({0x8000, -20, 30}));
        assert(recorder.total_frames() == 3);
        assert(!std::filesystem::exists(path));
        assert(recorder.finalize());
    }
    const auto loaded = aero::replay::load_trace(path);
    assert(loaded);
    assert(loaded.trace->total_frames() == 3);
    aero::replay::InputFrame frame{};
    assert(loaded.trace->frame_at(1, frame) && frame.buttons == 0);
    assert(loaded.trace->frame_at(2, frame) && frame.buttons == 0x8000 &&
           frame.stick_x == -20 && frame.stick_y == 30);
    std::filesystem::remove(path);
}

}

int main() {
    valid_trace_roundtrip();
    rejects_bad_trace_shape();
    recorder_coalesces_and_publishes();
    return 0;
}

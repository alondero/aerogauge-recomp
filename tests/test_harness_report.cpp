#include "aero_harness_report.h"

#include <cassert>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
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

std::filesystem::path temp_path() {
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::filesystem::temp_directory_path() /
        ("aero-harness-result-" + std::to_string(nonce) + ".json");
}

}

int main() {
    const auto path = temp_path();
    set_environment("AERO_HARNESS_RESULT", path.string());
    aero::harness::Snapshot snapshot;
    snapshot.threads = 4;
    snapshot.vis = 123;
    snapshot.first_vi = true;
    snapshot.max_state = 7;
    snapshot.swaps = 100;
    snapshot.loaded_track = 2;
    aero::harness::WarpReport warp;
    warp.requested = true;
    warp.applied = true;
    warp.track = 2;
    warp.craft = 1;
    aero::harness::write_result(snapshot, warp, {"bounded_exit", 0});
    aero::harness::write_result(snapshot, warp, {"bounded_exit", 0});
    assert(std::filesystem::exists(path));
    assert(!std::filesystem::exists(path.string() + ".tmp"));
    std::string text;
    {
        std::ifstream input(path, std::ios::binary);
        std::stringstream buffer;
        buffer << input.rdbuf();
        text = buffer.str();
    }
    assert(text.find("\"schema\": 1") != std::string::npos);
    assert(text.find("\"outcome\": \"passed\"") != std::string::npos);
    assert(text.find("\"reason\": \"bounded_exit\"") != std::string::npos);
    assert(text.find("\"exit_code\": 0") != std::string::npos);
    assert(text.find("\"vis\": 123") != std::string::npos);
    assert(text.find("\"swaps\": 100") != std::string::npos);
    assert(text.find("\"max_state\": 7") != std::string::npos);
    assert(text.find("\"loaded_track\": 2") != std::string::npos);
    assert(text.find("\"requested\": true") != std::string::npos);
    assert(text.find("\"applied\": true") != std::string::npos);
    assert(text.find("\"configured\": false") != std::string::npos);
    std::filesystem::remove(path);
    clear_environment("AERO_HARNESS_RESULT");
    return 0;
}

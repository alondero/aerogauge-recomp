#include "aero_replay_runtime.h"

#include "aero_replay.h"

#include <cstdlib>
#include <memory>
#include <mutex>

namespace aero::replay_runtime {
namespace {

struct Runtime {
    std::mutex mutex;
    bool initialized = false;
    bool configured = false;
    bool playback = false;
    bool recording = false;
    bool failed = false;
    bool complete = false;
    bool exit_on_end = true;
    bool finalize_attempted = false;
    std::uint64_t start_delay = 0;
    std::uint64_t frames_consumed = 0;
    std::string reason;
    std::unique_ptr<replay::Trace> trace;
    std::unique_ptr<replay::Recorder> recorder;
};

Runtime g_runtime;

std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

bool parse_unsigned(const std::string& text, std::uint64_t maximum, std::uint64_t& output) {
    if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos) return false;
    try {
        const auto value = std::stoull(text);
        if (value > maximum) return false;
        output = value;
        return true;
    } catch (...) {
        return false;
    }
}

bool parse_boolean(const std::string& text, bool& output) {
    if (text == "1" || text == "true" || text == "yes") {
        output = true;
        return true;
    }
    if (text == "0" || text == "false" || text == "no") {
        output = false;
        return true;
    }
    return false;
}

void fail_locked(Runtime& runtime, const char* reason) {
    runtime.failed = true;
    runtime.reason = reason;
}

}

bool initialize_from_environment() {
    std::lock_guard lock(g_runtime.mutex);
    if (g_runtime.initialized) return !g_runtime.failed;
    g_runtime.initialized = true;

    const auto replay_path = environment("AERO_INPUT_REPLAY");
    const auto record_path = environment("AERO_INPUT_RECORD");
    if (!replay_path.empty() && !record_path.empty()) {
        fail_locked(g_runtime, "invalid_configuration");
        return false;
    }

    const auto exit_text = environment("AERO_INPUT_EXIT_ON_END");
    if (!exit_text.empty() && !parse_boolean(exit_text, g_runtime.exit_on_end)) {
        fail_locked(g_runtime, "invalid_configuration");
        return false;
    }
    const auto delay_text = environment("AERO_INPUT_START_DELAY");
    if (!delay_text.empty() && !parse_unsigned(delay_text, 1000000, g_runtime.start_delay)) {
        fail_locked(g_runtime, "invalid_configuration");
        return false;
    }

    if (!replay_path.empty()) {
        auto loaded = replay::load_trace(replay_path);
        if (!loaded) {
            fail_locked(g_runtime, "invalid_replay");
            return false;
        }
        g_runtime.trace = std::move(loaded.trace);
        g_runtime.playback = true;
        g_runtime.configured = true;
        if (g_runtime.trace->total_frames() == 0) {
            fail_locked(g_runtime, "invalid_replay");
            return false;
        }
    } else if (!record_path.empty()) {
        g_runtime.recorder = std::make_unique<replay::Recorder>(record_path);
        if (!g_runtime.recorder->ready()) {
            fail_locked(g_runtime, "invalid_recording");
            return false;
        }
        g_runtime.recording = true;
        g_runtime.configured = true;
    }
    return true;
}

bool finalize() {
    std::lock_guard lock(g_runtime.mutex);
    if (!g_runtime.recorder || g_runtime.finalize_attempted) return !g_runtime.failed;
    g_runtime.finalize_attempted = true;
    if (!g_runtime.recorder->finalize()) {
        fail_locked(g_runtime, "recording_finalize_failed");
        return false;
    }
    return !g_runtime.failed;
}

bool should_exit() {
    std::lock_guard lock(g_runtime.mutex);
    if (g_runtime.failed) return true;
    return g_runtime.playback && g_runtime.complete && g_runtime.exit_on_end;
}

Status status() {
    std::lock_guard lock(g_runtime.mutex);
    Status output;
    output.configured = g_runtime.configured;
    output.playback = g_runtime.playback;
    output.recording = g_runtime.recording;
    output.active = g_runtime.configured && !g_runtime.failed;
    output.failed = g_runtime.failed;
    output.complete = g_runtime.complete;
    output.frames_consumed = g_runtime.frames_consumed;
    output.total_frames = g_runtime.trace ? g_runtime.trace->total_frames() :
        (g_runtime.recorder ? g_runtime.recorder->total_frames() : 0);
    return output;
}

std::string terminal_reason() {
    std::lock_guard lock(g_runtime.mutex);
    return g_runtime.reason;
}

void input_frame_callback(std::uint16_t& buttons, std::int8_t& stick_x, std::int8_t& stick_y) {
    std::lock_guard lock(g_runtime.mutex);
    if (!g_runtime.configured || g_runtime.failed) return;

    if (g_runtime.playback) {
        const auto neutral = [&]() {
            buttons = 0;
            stick_x = 0;
            stick_y = 0;
        };
        if (g_runtime.complete) {
            neutral();
            return;
        }
        if (g_runtime.start_delay != 0) {
            --g_runtime.start_delay;
            neutral();
            return;
        }
        replay::InputFrame frame{};
        if (!g_runtime.trace->frame_at(g_runtime.frames_consumed, frame)) {
            fail_locked(g_runtime, "replay_frame_missing");
            neutral();
            return;
        }
        buttons = frame.buttons;
        stick_x = frame.stick_x;
        stick_y = frame.stick_y;
        ++g_runtime.frames_consumed;
        if (g_runtime.frames_consumed == g_runtime.trace->total_frames()) {
            g_runtime.complete = true;
            g_runtime.reason = "replay_complete";
        }
        return;
    }

    if (g_runtime.recording && g_runtime.recorder &&
        !g_runtime.recorder->observe(replay::InputFrame{buttons, stick_x, stick_y})) {
        fail_locked(g_runtime, "recording_observe_failed");
    }
}

}

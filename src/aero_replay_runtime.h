#ifndef AERO_REPLAY_RUNTIME_H
#define AERO_REPLAY_RUNTIME_H

#include <cstdint>
#include <string>

namespace aero::replay_runtime {

struct Status {
    bool configured = false;
    bool playback = false;
    bool recording = false;
    bool active = false;
    bool failed = false;
    bool complete = false;
    std::uint64_t frames_consumed = 0;
    std::uint64_t total_frames = 0;
};

bool initialize_from_environment();
bool finalize();
bool should_exit();
Status status();
std::string terminal_reason();
void input_frame_callback(std::uint16_t& buttons, std::int8_t& stick_x, std::int8_t& stick_y);

}

#endif

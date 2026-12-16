#ifndef AERO_REPLAY_H
#define AERO_REPLAY_H

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace aero::replay {

struct InputFrame {
    std::uint16_t buttons = 0;
    std::int8_t stick_x = 0;
    std::int8_t stick_y = 0;

    friend bool operator==(const InputFrame&, const InputFrame&) = default;
};

class Trace {
public:
    explicit Trace(std::vector<InputFrame> frames);

    std::size_t total_frames() const;
    bool frame_at(std::size_t index, InputFrame& output) const;

private:
    std::vector<InputFrame> frames_;
};

struct LoadResult {
    std::unique_ptr<Trace> trace;
    std::string error;

    explicit operator bool() const { return trace != nullptr; }
};

LoadResult load_trace(const std::filesystem::path& path);

class Recorder {
public:
    explicit Recorder(const std::filesystem::path& path);
    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;

    bool ready() const;
    bool observe(const InputFrame& frame);
    bool finalize();
    std::size_t total_frames() const;
    const std::string& error() const;

private:
    struct PendingRun {
        InputFrame frame;
        std::uint64_t frames = 0;
    };

    std::filesystem::path path_;
    std::vector<PendingRun> runs_;
    std::size_t total_frames_ = 0;
    std::string error_;
    bool ready_ = true;
    bool finalized_ = false;
};

}

#endif

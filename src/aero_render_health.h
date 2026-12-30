#ifndef AERO_RENDER_HEALTH_H
#define AERO_RENDER_HEALTH_H

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <optional>
#include <string>

namespace aero::render_health {

using Clock = std::chrono::steady_clock;

inline constexpr std::chrono::seconds kWindow{10};
inline constexpr std::chrono::seconds kLongestWindow{15};
inline constexpr std::chrono::seconds kRepeat{60};
inline constexpr double kSlowFps = 10.0;
inline constexpr double kRecoveredFps = 15.0;

enum class Step { Idle, DisplayList, ScreenUpdate };
enum class Stall { NoFrames, OutsideRenderer, DisplayListCpu, Gpu, RenderThread, Presentation, ScreenUpdate };

struct Timings {
    double display_list_cpu_ms = 0.0;
    double render_ms = 0.0;
    double gpu_ms = 0.0;
};

struct Report {
    bool recovered = false;
    int frames = 0;
    double seconds = 0.0;
    double fps = 0.0;
    double display_list_share = 0.0;
    double screen_update_share = 0.0;
    Step step = Step::Idle;
    Timings timings;
    Stall stall = Stall::NoFrames;
};

inline double recent_average(const double* values, size_t size, size_t next, size_t wanted = 8) {
    double total = 0.0;
    size_t used = 0;
    for (size_t back = 1; back <= std::min(size, wanted); ++back) {
        const double value = values[(next + size - back) % size];
        if (!std::isfinite(value) || value <= 0.0) continue;
        total += value;
        ++used;
    }
    return used == 0 ? 0.0 : total / double(used);
}

inline Stall classify(const Report& report) {
    if (report.frames <= 0) return Stall::NoFrames;
    if (report.screen_update_share >= 0.5) return Stall::ScreenUpdate;
    if (report.display_list_share < 0.5) return Stall::OutsideRenderer;
    const double half_frame_ms = report.seconds * 1000.0 / report.frames / 2.0;
    if (report.timings.display_list_cpu_ms >= half_frame_ms) return Stall::DisplayListCpu;
    if (report.timings.render_ms < half_frame_ms) return Stall::Presentation;
    return report.timings.gpu_ms >= report.timings.render_ms / 2.0 ? Stall::Gpu : Stall::RenderThread;
}

inline const char* describe(Stall stall) {
    switch (stall) {
        case Stall::NoFrames:        return "no frames completed";
        case Stall::OutsideRenderer: return "outside the renderer";
        case Stall::DisplayListCpu:  return "display list processing on the CPU";
        case Stall::Gpu:             return "GPU rendering";
        case Stall::RenderThread:    return "render thread";
        case Stall::Presentation:    return "presenting frames to the window";
        case Stall::ScreenUpdate:    return "screen update";
    }
    return "unknown";
}

inline const char* describe(Step step) {
    switch (step) {
        case Step::Idle:         return "waiting for the game";
        case Step::DisplayList:  return "in a display list";
        case Step::ScreenUpdate: return "in a screen update";
    }
    return "unknown";
}

inline std::string format(const Report& report) {
    char text[512];
    if (report.recovered) {
        std::snprintf(text, sizeof(text), "rendering recovered: %.1f fps", report.fps);
        return text;
    }
    std::snprintf(text, sizeof(text),
                  "slow rendering: %d frames in %.1f s (%.1f fps); likely stall: %s"
                  " | graphics thread %s, display lists %.0f%%, screen updates %.0f%%"
                  " | recent average ms: display list CPU %.1f, render %.1f, GPU %.1f",
                  report.frames, report.seconds, report.fps, describe(report.stall),
                  describe(report.step), report.display_list_share * 100.0,
                  report.screen_update_share * 100.0, report.timings.display_list_cpu_ms,
                  report.timings.render_ms, report.timings.gpu_ms);
    return text;
}

inline std::string format_driver(uint32_t vendor, uint64_t version, bool windows_version) {
    if (version == 0) return "unknown";
    char text[96];
    if (!windows_version) {
        std::snprintf(text, sizeof(text), "0x%llx", (unsigned long long)version);
        return text;
    }
    const unsigned parts[4] = {unsigned(version >> 48) & 0xFFFFu, unsigned(version >> 32) & 0xFFFFu,
                               unsigned(version >> 16) & 0xFFFFu, unsigned(version) & 0xFFFFu};
    const int length = std::snprintf(text, sizeof(text), "%u.%u.%u.%u", parts[0], parts[1], parts[2], parts[3]);
    if (vendor == 0x10DE) {
        const unsigned release = (parts[2] * 10000u + parts[3]) % 100000u;
        std::snprintf(text + length, sizeof(text) - size_t(length), " (NVIDIA %u.%02u)", release / 100u,
                      release % 100u);
    }
    return text;
}

class Monitor {
public:
    void begin(Step step) {
        std::lock_guard lock(mutex_);
        begin_locked(step, Clock::now());
    }

    void begin(Step step, Clock::time_point now) {
        std::lock_guard lock(mutex_);
        begin_locked(step, now);
    }

    void end() {
        std::lock_guard lock(mutex_);
        end_locked(Clock::now());
    }

    void end(Clock::time_point now) {
        std::lock_guard lock(mutex_);
        end_locked(now);
    }

    void set_timings(const Timings& timings) {
        std::lock_guard lock(mutex_);
        timings_ = timings;
    }

    std::optional<Report> tick(int total_frames) {
        std::lock_guard lock(mutex_);
        return tick_locked(total_frames, Clock::now());
    }

    std::optional<Report> tick(int total_frames, Clock::time_point now) {
        std::lock_guard lock(mutex_);
        return tick_locked(total_frames, now);
    }

private:
    Clock::time_point advance(Clock::time_point now) {
        latest_ = std::max(latest_, now);
        return latest_;
    }

    void begin_locked(Step step, Clock::time_point now) {
        now = advance(now);
        settle(now);
        step_ = step;
        active_ = true;
    }

    void end_locked(Clock::time_point now) {
        settle(advance(now));
        step_ = Step::Idle;
    }

    std::optional<Report> tick_locked(int total_frames, Clock::time_point now) {
        now = advance(now);
        if (!active_) return std::nullopt;
        if (!window_open_) {
            open_window(total_frames, now);
            return std::nullopt;
        }
        const auto elapsed = now - window_start_;
        if (elapsed < kWindow) return std::nullopt;

        settle(now);
        Report report;
        report.frames = total_frames - window_frames_;
        report.seconds = std::chrono::duration<double>(elapsed).count();
        report.fps = report.frames / report.seconds;
        report.display_list_share = std::chrono::duration<double>(display_list_busy_).count() / report.seconds;
        report.screen_update_share = std::chrono::duration<double>(screen_update_busy_).count() / report.seconds;
        report.step = step_;
        report.timings = timings_;
        report.stall = classify(report);
        open_window(total_frames, now);

        if (elapsed > kLongestWindow) return std::nullopt;
        if (report.fps < kSlowFps) {
            if (slow_ && now - last_warning_ < kRepeat) return std::nullopt;
            slow_ = true;
            last_warning_ = now;
            return report;
        }
        if (slow_ && report.fps >= kRecoveredFps) {
            slow_ = false;
            report.recovered = true;
            return report;
        }
        return std::nullopt;
    }

    void settle(Clock::time_point now) {
        const auto busy = now - step_since_;
        if (step_ == Step::DisplayList) display_list_busy_ += busy;
        if (step_ == Step::ScreenUpdate) screen_update_busy_ += busy;
        step_since_ = now;
    }

    void open_window(int total_frames, Clock::time_point now) {
        window_open_ = true;
        window_start_ = now;
        window_frames_ = total_frames;
        display_list_busy_ = {};
        screen_update_busy_ = {};
        step_since_ = now;
    }

    std::mutex mutex_;
    bool active_ = false;
    bool window_open_ = false;
    bool slow_ = false;
    int window_frames_ = 0;
    Step step_ = Step::Idle;
    Timings timings_;
    Clock::time_point latest_{};
    Clock::time_point step_since_{};
    Clock::time_point window_start_{};
    Clock::time_point last_warning_{};
    Clock::duration display_list_busy_{};
    Clock::duration screen_update_busy_{};
};

inline Monitor& monitor() {
    static Monitor instance;
    return instance;
}

class StepScope {
public:
    explicit StepScope(Step step) { monitor().begin(step); }
    ~StepScope() { monitor().end(); }
    StepScope(const StepScope&) = delete;
    StepScope& operator=(const StepScope&) = delete;
};

}

#endif

#ifndef AERO_RACE_PACING_H
#define AERO_RACE_PACING_H

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <optional>
#include <string>

namespace aero::race_pacing {

inline constexpr int kFrameRefreshes = 2;
inline constexpr double kRefreshMs = 1000.0 / 60.0;

enum class Stage { Racing, Paused, Ended };

struct Report {
    int frames = 0;
    int late = 0;
    int longest_frame = 0;
    int slow_display_lists = 0;
    double longest_display_list_ms = 0.0;
};

inline std::string format(const Report& report, uint32_t display_rate) {
    const std::string display = display_rate == 0 ? "rate unknown" : std::to_string(display_rate) + " Hz";
    char text[256];
    std::snprintf(text, sizeof(text),
                  "race: %d game frames, %d late (%.1f%%), longest %.0f ms"
                  " | display lists over one refresh: %d, longest %.1f ms | display %s",
                  report.frames, report.late, 100.0 * report.late / std::max(report.frames, 1),
                  report.longest_frame * kRefreshMs, report.slow_display_lists, report.longest_display_list_ms,
                  display.c_str());
    return text;
}

class Monitor {
public:
    std::optional<Report> refresh(Stage stage, uint32_t framebuffer) {
        std::lock_guard lock(mutex_);
        racing_ = stage == Stage::Racing;
        const bool new_frame = framebuffer != framebuffer_;
        framebuffer_ = framebuffer;
        if (!racing_) {
            refreshes_.reset();
            return stage == Stage::Ended ? take() : std::nullopt;
        }
        if (refreshes_) ++*refreshes_;
        if (!new_frame) return std::nullopt;
        if (refreshes_) {
            ++report_.frames;
            report_.late += *refreshes_ > kFrameRefreshes;
            report_.longest_frame = std::max(report_.longest_frame, *refreshes_);
        }
        refreshes_ = 0;
        return std::nullopt;
    }

    void add_display_list(double milliseconds) {
        std::lock_guard lock(mutex_);
        if (!racing_) return;
        report_.slow_display_lists += milliseconds > kRefreshMs;
        report_.longest_display_list_ms = std::max(report_.longest_display_list_ms, milliseconds);
    }

    std::optional<Report> finish() {
        std::lock_guard lock(mutex_);
        return take();
    }

private:
    std::optional<Report> take() {
        const Report report = report_;
        report_ = {};
        return report.frames > 0 ? std::optional(report) : std::nullopt;
    }

    std::mutex mutex_;
    bool racing_ = false;
    uint32_t framebuffer_ = 0;
    std::optional<int> refreshes_;
    Report report_;
};

inline Monitor& monitor() {
    static Monitor instance;
    return instance;
}

}

#endif

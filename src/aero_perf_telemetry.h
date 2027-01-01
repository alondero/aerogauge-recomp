#ifndef AERO_PERF_TELEMETRY_H
#define AERO_PERF_TELEMETRY_H

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace aero::perf {

using Clock = std::chrono::steady_clock;

inline constexpr size_t kFrames = 240;

struct Percentiles {
    float p50 = 0.0f;
    float p95 = 0.0f;
    float p99 = 0.0f;
};

Percentiles percentiles(const float* milliseconds, size_t count);

class FrameRing {
public:
    void add(float milliseconds);
    size_t copy(std::array<float, kFrames>& frames) const;

private:
    std::array<std::atomic<float>, kFrames> frames_{};
    std::atomic<uint64_t> count_{0};
};

class RateCounter {
public:
    void tick(Clock::time_point now);
    float rate(Clock::time_point now) const;

private:
    static constexpr auto kWindow = std::chrono::milliseconds(500);
    static constexpr auto kSilence = std::chrono::milliseconds(1500);

    Clock::time_point start_{};
    int ticks_ = 0;
    std::atomic<Clock::rep> last_{0};
    std::atomic<float> rate_{0.0f};
};

struct Renderer {
    uint32_t width = 0;
    uint32_t height = 0;
    float scale = 1.0f;
    float dynamic_scale = 1.0f;
    bool is_dynamic = false;
    uint32_t shaders_queued = 0;
    uint32_t shaders_ready = 0;
    uint32_t textures_queued = 0;
    uint32_t textures_mib = 0;
    uint32_t texture_pool_mib = 0;
    uint32_t audio_rebuffers = 0;
    uint32_t simulation_hz = 30;
    const char* backend = "";
};

static_assert(std::is_trivially_copyable_v<Renderer> && sizeof(Renderer) % sizeof(uint32_t) == 0);

struct Snapshot {
    std::array<float, kFrames> frames{};
    size_t frame_count = 0;
    Percentiles frame_ms;
    float present_fps = 0.0f;
    float vi_hz = 0.0f;
    float swap_hz = 0.0f;
    float render_ms = 0.0f;
    float gpu_ms = 0.0f;
    Renderer renderer;
};

class Telemetry {
public:
    Telemetry() { set_renderer({}); }

    void add_present(Clock::time_point now);
    void add_render(double total_ms, double gpu_ms);
    void add_refresh(Clock::time_point now, uint32_t framebuffer);
    void set_renderer(const Renderer& renderer);
    void read(Snapshot& snapshot, Clock::time_point now) const;

private:
    FrameRing frames_;
    RateCounter presents_;
    RateCounter refreshes_;
    RateCounter swaps_;
    Clock::time_point last_present_{};
    uint32_t framebuffer_ = 0;
    std::atomic<float> render_ms_{0.0f};
    std::atomic<float> gpu_ms_{0.0f};
    std::array<std::atomic<uint32_t>, sizeof(Renderer) / sizeof(uint32_t)> renderer_{};
    std::atomic<uint32_t> renderer_serial_{0};
};

Telemetry& telemetry();

}

#endif

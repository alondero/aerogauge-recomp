#include "aero_perf_telemetry.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace aero::perf {
namespace {

float smoothed(float shown, double sample) {
    return shown <= 0.0f ? float(sample) : shown + (float(sample) - shown) * 0.1f;
}

}

Percentiles percentiles(const float* milliseconds, size_t count) {
    count = std::min(count, kFrames);
    if (count == 0) return {};
    std::array<float, kFrames> sorted;
    std::copy_n(milliseconds, count, sorted.begin());
    std::sort(sorted.begin(), sorted.begin() + ptrdiff_t(count));
    const auto at = [&](float share) {
        return sorted[std::clamp<size_t>(size_t(std::ceil(share * float(count))), 1, count) - 1];
    };
    return {at(0.50f), at(0.95f), at(0.99f)};
}

void FrameRing::add(float milliseconds) {
    const uint64_t count = count_.load(std::memory_order_relaxed);
    frames_[count % kFrames].store(milliseconds, std::memory_order_relaxed);
    count_.store(count + 1, std::memory_order_release);
}

size_t FrameRing::copy(std::array<float, kFrames>& frames) const {
    const uint64_t count = count_.load(std::memory_order_acquire);
    const size_t used = size_t(std::min<uint64_t>(count, kFrames));
    for (size_t i = 0; i < used; ++i)
        frames[i] = frames_[(count - used + i) % kFrames].load(std::memory_order_relaxed);
    return used;
}

void RateCounter::tick(Clock::time_point now) {
    last_.store(now.time_since_epoch().count(), std::memory_order_relaxed);
    if (start_ == Clock::time_point{} || now - start_ > kSilence) {
        start_ = now;
        ticks_ = 0;
        return;
    }
    ++ticks_;
    if (now - start_ < kWindow) return;
    rate_.store(float(ticks_ / std::chrono::duration<double>(now - start_).count()), std::memory_order_relaxed);
    start_ = now;
    ticks_ = 0;
}

float RateCounter::rate(Clock::time_point now) const {
    const Clock::time_point last{Clock::duration(last_.load(std::memory_order_relaxed))};
    return now - last > kSilence ? 0.0f : rate_.load(std::memory_order_relaxed);
}

void Telemetry::add_present(Clock::time_point now) {
    presents_.tick(now);
    if (last_present_ != Clock::time_point{})
        frames_.add(std::chrono::duration<float, std::milli>(now - last_present_).count());
    last_present_ = now;
}

void Telemetry::add_render(double total_ms, double gpu_ms) {
    render_ms_.store(smoothed(render_ms_.load(std::memory_order_relaxed), total_ms), std::memory_order_relaxed);
    gpu_ms_.store(smoothed(gpu_ms_.load(std::memory_order_relaxed), gpu_ms), std::memory_order_relaxed);
}

void Telemetry::add_refresh(Clock::time_point now, uint32_t framebuffer) {
    refreshes_.tick(now);
    if (framebuffer != framebuffer_) swaps_.tick(now);
    framebuffer_ = framebuffer;
}

void Telemetry::set_renderer(const Renderer& renderer) {
    std::array<uint32_t, sizeof(Renderer) / sizeof(uint32_t)> words;
    std::memcpy(words.data(), &renderer, sizeof(renderer));
    const uint32_t serial = renderer_serial_.load(std::memory_order_relaxed);
    renderer_serial_.store(serial + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    for (size_t i = 0; i < words.size(); ++i) renderer_[i].store(words[i], std::memory_order_relaxed);
    renderer_serial_.store(serial + 2, std::memory_order_release);
}

void Telemetry::read(Snapshot& snapshot, Clock::time_point now) const {
    snapshot.frame_count = frames_.copy(snapshot.frames);
    snapshot.frame_ms = percentiles(snapshot.frames.data(), snapshot.frame_count);
    snapshot.present_fps = presents_.rate(now);
    snapshot.vi_hz = refreshes_.rate(now);
    snapshot.swap_hz = swaps_.rate(now);
    snapshot.render_ms = render_ms_.load(std::memory_order_relaxed);
    snapshot.gpu_ms = gpu_ms_.load(std::memory_order_relaxed);
    std::array<uint32_t, sizeof(Renderer) / sizeof(uint32_t)> words;
    uint32_t before;
    uint32_t after;
    do {
        before = renderer_serial_.load(std::memory_order_acquire);
        for (size_t i = 0; i < words.size(); ++i) words[i] = renderer_[i].load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        after = renderer_serial_.load(std::memory_order_relaxed);
    } while (before != after || (before & 1u) != 0);
    std::memcpy(static_cast<void*>(&snapshot.renderer), words.data(), sizeof(snapshot.renderer));
}

Telemetry& telemetry() {
    static Telemetry instance;
    return instance;
}

}

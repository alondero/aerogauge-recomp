#include "aero_drs.h"
#include "aero_perf_telemetry.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <thread>

namespace {

using aero::drs::Controller;
using aero::drs::Limits;
using namespace std::chrono_literals;

int failures = 0;

void check(bool condition, const char* what) {
    if (condition) return;
    std::fprintf(stderr, "FAIL: %s\n", what);
    ++failures;
}

bool is_step(float scale) { return std::fabs(scale / aero::drs::kStep - std::round(scale / aero::drs::kStep)) < 1e-3f; }

bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

void test_spike_and_recovery() {
    const Limits limits;
    Controller controller;
    int reached = 0;
    for (int frame = 1; frame <= 60; ++frame) {
        const float scale = controller.observe({22.0, 22.0}, limits);
        check(scale >= limits.minimum && scale <= limits.maximum && is_step(scale), "the scale stays on its steps");
        if (reached == 0 && near(scale, limits.minimum)) reached = frame;
    }
    check(reached > 0 && reached <= 15, "slow frames reach the minimum within 15 frames");
    float previous = controller.scale();
    for (int frame = 0; frame < 6000; ++frame) {
        const float scale = controller.observe({10.0, 10.0}, limits);
        check(scale >= previous && scale <= limits.maximum, "recovery only rises");
        previous = scale;
    }
    check(near(previous, limits.maximum), "fast frames reach the maximum");
}

void test_jitter_and_stalls() {
    std::mt19937 random(7);
    std::uniform_real_distribution<double> noise(15.5, 17.5);
    const Limits limits;
    Controller controller;
    int changes = 0;
    for (int frame = 0; frame < 300; ++frame) {
        const float before = controller.scale();
        const double cost = noise(random);
        changes += controller.observe({cost, cost}, limits) != before;
    }
    check(changes <= 2, "jitter around the target does not move the scale");
    check(near(controller.observe({500.0, 500.0}, limits), 1.0f), "one stall is ignored");
    for (int frame = 0; frame < 10; ++frame) controller.observe({12.0, 12.0}, limits);
    check(near(controller.scale(), 1.0f), "nothing follows from one stall");
    controller.observe({std::nan(""), 0.0}, limits);
    controller.observe({-1.0, 0.0}, limits);
    for (const double broken : {std::nan(""), HUGE_VAL, -HUGE_VAL}) {
        for (int frame = 0; frame < 40; ++frame) controller.observe({25.0, broken}, limits);
    }
    check(near(controller.scale(), 1.0f), "invalid times are ignored");
    for (int frame = 0; frame < 40; ++frame) controller.observe({80.0, 80.0}, limits);
    check(near(controller.scale(), limits.minimum), "a lasting overload is not a stall");
}

void test_real_load(double full_scale_ms, float expected_at_least, float expected_at_most) {
    std::mt19937 random(11);
    std::normal_distribution<double> noise(1.0, 0.03);
    const Limits limits;
    Controller controller;
    int changes = 0;
    int slow = 0;
    for (int frame = 0; frame < 6000; ++frame) {
        const float before = controller.scale();
        const double gpu = full_scale_ms * before * before * noise(random);
        const float after = controller.observe({gpu + 2.0, gpu}, limits);
        if (frame < 600) continue;
        changes += after != before;
        slow += gpu + 2.0 > limits.target_ms;
    }
    check(changes <= 24, "a steady load settles");
    check(slow <= 540 || near(controller.scale(), limits.minimum), "a settled scale holds the target");
    check(controller.scale() >= expected_at_least - 1e-3f && controller.scale() <= expected_at_most + 1e-3f,
          "a steady load finds its scale");
}

void test_limits() {
    Controller controller;
    for (int frame = 0; frame < 60; ++frame) controller.observe({30.0, 3.0}, {});
    check(near(controller.scale(), 1.0f), "a slow processor does not cost resolution");
    Limits wide{1000.0 / 60.0, 0.5f, 2.0f};
    for (int frame = 0; frame < 4000; ++frame) controller.observe({2.0, 1.0}, wide);
    check(near(controller.scale(), 2.0f), "spare time can supersample");
    check(near(controller.observe({2.0, 1.0}, {}), 1.0f), "a lower maximum applies at once");
    for (int frame = 0; frame < 2; ++frame) controller.observe({25.0, 25.0}, {});
    controller.hold();
    controller.observe({25.0, 25.0}, {});
    check(near(controller.scale(), 1.0f), "a hold forgets the frames before it");
}

void test_percentiles() {
    std::array<float, aero::perf::kFrames> frames{};
    for (size_t i = 0; i < 200; ++i) frames[i] = float((i * 73) % 200 + 1);
    const auto found = aero::perf::percentiles(frames.data(), 200);
    check(found.p50 == 100.0f && found.p95 == 190.0f && found.p99 == 198.0f, "percentiles");
    const float one = 5.0f;
    check(aero::perf::percentiles(&one, 1).p99 == 5.0f && aero::perf::percentiles(&one, 0).p50 == 0.0f, "few frames");
}

void test_rates() {
    const auto telemetry = std::make_unique<aero::perf::Telemetry>();
    const auto start = aero::perf::Clock::now();
    auto now = start;
    uint32_t framebuffer = 0;
    for (int step = 0; step < 1200; ++step) {
        now = start + step * 1000000us / 120;
        telemetry->add_present(now);
        if (step % 2 == 0) telemetry->add_refresh(now, framebuffer);
        if (step % 4 == 0) ++framebuffer;
    }
    aero::perf::Snapshot shown;
    telemetry->read(shown, now);
    check(std::fabs(shown.present_fps - 120.0f) < 2.0f, "presented frames");
    check(std::fabs(shown.vi_hz - 60.0f) < 2.0f, "video refreshes");
    check(std::fabs(shown.swap_hz - 30.0f) < 2.0f, "game frames");
    check(shown.frame_count == aero::perf::kFrames && std::fabs(shown.frame_ms.p50 - 8.333f) < 0.01f, "frame times");
    telemetry->read(shown, now + 5s);
    check(shown.present_fps == 0.0f && shown.vi_hz == 0.0f, "a stopped game has no rate");
}

void test_threads() {
    const auto telemetry = std::make_unique<aero::perf::Telemetry>();
    std::atomic<bool> done{false};
    std::thread writer([&] {
        const auto start = aero::perf::Clock::now();
        for (uint32_t i = 1; i <= 200'000; ++i) {
            aero::perf::Renderer renderer;
            renderer.width = renderer.height = renderer.shaders_queued = renderer.simulation_hz = i;
            telemetry->set_renderer(renderer);
            telemetry->add_present(start + i * 1ms);
            telemetry->add_render(i, i);
        }
        done = true;
    });
    int torn = 0;
    aero::perf::Snapshot shown;
    while (!done) {
        telemetry->read(shown, aero::perf::Clock::now());
        const auto& renderer = shown.renderer;
        torn += renderer.width != 0 && (renderer.width != renderer.height || renderer.width != renderer.simulation_hz);
        for (size_t i = 0; i < shown.frame_count; ++i) torn += std::fabs(shown.frames[i] - 1.0f) > 1e-3f;
    }
    writer.join();
    check(torn == 0, "a reader never sees a half-written snapshot");
}

}

int main() {
    test_spike_and_recovery();
    test_jitter_and_stalls();
    test_real_load(12.0, 1.0f, 1.0f);
    test_real_load(20.0, 0.75f, 0.85f);
    test_real_load(60.0, 0.60f, 0.60f);
    test_limits();
    test_percentiles();
    test_rates();
    test_threads();
    if (failures == 0) std::puts("drs_and_perf_overlay: PASS");
    return failures == 0 ? 0 : 1;
}

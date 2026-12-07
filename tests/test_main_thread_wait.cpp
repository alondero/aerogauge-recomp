// Host test for the runtime main thread's event/deadline wait contract.
// The SDL thread may sleep between input samples, but an explicit lifecycle
// or shutdown wake must not wait for the next input deadline.
#undef NDEBUG
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

#include "ultramodern/main_thread.hpp"

namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}
}

int main() {
    // No signal: the wait reaches its deadline instead of returning immediately.
    auto start = Clock::now();
    require(!ultramodern::main_thread::wait_for_event_or(15ms),
            "an unsignalled wait must reach its deadline");
    const auto deadline_elapsed = Clock::now() - start;
    require(deadline_elapsed >= 10ms, "the deadline wait returned early");
    require(deadline_elapsed < 500ms, "the deadline wait overshot its bound");

    // A signal already published before the wait is consumed immediately.
    ultramodern::main_thread::wake();
    start = Clock::now();
    require(ultramodern::main_thread::wait_for_event_or(2s),
            "a published wake must be observed");
    require(Clock::now() - start < 500ms, "a published wake waited for the deadline");

    // That signal is consumed: it must not suppress the next deadline.
    require(!ultramodern::main_thread::wait_for_event_or(1ms),
            "a consumed wake must not suppress the next deadline");

    // A signal from another thread wakes a wait already in progress.
    std::atomic<bool> woken{false};
    std::atomic<long long> elapsed_ms{0};
    std::thread waiter([&] {
        const auto wait_start = Clock::now();
        woken.store(ultramodern::main_thread::wait_for_event_or(2s), std::memory_order_release);
        elapsed_ms.store(std::chrono::duration_cast<std::chrono::milliseconds>(
            Clock::now() - wait_start).count(), std::memory_order_release);
    });
    std::this_thread::sleep_for(20ms);
    ultramodern::main_thread::wake();
    waiter.join();
    require(woken.load(std::memory_order_acquire), "a concurrent wake must be observed");
    require(elapsed_ms.load(std::memory_order_acquire) < 500,
            "a concurrent wake waited for the deadline");

    std::puts("PASS main-thread wait: bounded deadline and prompt explicit wake");
    return 0;
}

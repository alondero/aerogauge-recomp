
#undef NDEBUG
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <vector>

#include "ultramodern/shutdown.hpp"

namespace {

constexpr int kThreadCount = 4;
constexpr int kLateThread = kThreadCount;
constexpr int kSlotCount = kThreadCount + 1;
std::atomic<int> g_wake_counts[kSlotCount];

void wake_thread(void* token) {
    const int index = static_cast<int>(reinterpret_cast<intptr_t>(token));
    assert(index >= 0 && index < kSlotCount);
    g_wake_counts[index].fetch_add(1, std::memory_order_relaxed);
}

int fail(const char* what) {
    std::fprintf(stderr, "FAIL: %s\n", what);
    return 1;
}

}

int main() {
    using namespace std::chrono_literals;

    if (ultramodern::shutdown::requested()) {
        return fail("the shutdown flag must start unset");
    }
    if (ultramodern::shutdown::pending_threads() != 0) {
        return fail("no guest thread may be registered at startup");
    }

    for (int i = 0; i < kThreadCount; ++i) {
        ultramodern::shutdown::register_thread(reinterpret_cast<void*>(static_cast<intptr_t>(i)),
                                               &wake_thread);
    }
    if (ultramodern::shutdown::pending_threads() != kThreadCount) {
        return fail("every registered guest thread must be counted as pending");
    }

    ultramodern::shutdown::request();
    if (!ultramodern::shutdown::requested()) {
        return fail("request() must publish the shutdown flag");
    }
    for (int i = 0; i < kThreadCount; ++i) {
        if (g_wake_counts[i].load(std::memory_order_relaxed) != 1) {
            return fail("request() must release every registered guest thread exactly once");
        }
    }

    ultramodern::shutdown::request();
    for (int i = 0; i < kThreadCount; ++i) {
        if (g_wake_counts[i].load(std::memory_order_relaxed) != 1) {
            return fail("request() must be idempotent");
        }
    }

    ultramodern::shutdown::register_thread(
        reinterpret_cast<void*>(static_cast<intptr_t>(kLateThread)), &wake_thread);
    if (g_wake_counts[kLateThread].load(std::memory_order_relaxed) != 1) {
        return fail("a guest thread registered after the request must be released at once");
    }
    if (ultramodern::shutdown::pending_threads() != kThreadCount + 1) {
        return fail("a late guest thread must be counted as pending");
    }

    if (ultramodern::shutdown::join_threads(20ms) != kThreadCount + 1) {
        return fail("join_threads() must report the guest threads that are still running");
    }

    ultramodern::shutdown::unregister_thread(reinterpret_cast<void*>(static_cast<intptr_t>(9999)));
    if (ultramodern::shutdown::pending_threads() != kThreadCount + 1) {
        return fail("unregistering an unknown token must not change the pending count");
    }

    for (int i = 0; i <= kLateThread; ++i) {
        ultramodern::shutdown::unregister_thread(
            reinterpret_cast<void*>(static_cast<intptr_t>(i)));
    }
    if (ultramodern::shutdown::pending_threads() != 0) {
        return fail("every unregistered guest thread must leave the pending count");
    }
    if (ultramodern::shutdown::join_threads(20ms) != 0) {
        return fail("join_threads() must report a clean join once every thread unwound");
    }

    std::printf("coordinated shutdown contract holds for %d guest threads\n", kThreadCount);
    return 0;
}

#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <thread>

inline std::atomic<bool> delayFlagReads = false;
inline std::atomic<int> flagReadsStarted = 0;
inline const std::thread::id mainThread = std::this_thread::get_id();

struct DelayedFlag {
    std::atomic<bool> value;
    DelayedFlag(bool initial = false) : value(initial) {}
    operator bool() const {
        const bool seen = value;
        if (seen && delayFlagReads) {
            ++flagReadsStarted;
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
        }
        return seen;
    }
    DelayedFlag &operator=(bool next) {
        const bool creator = std::this_thread::get_id() == mainThread;
        std::this_thread::sleep_for(std::chrono::milliseconds(creator ? 30 : 10));
        value = next;
        return *this;
    }
};

inline void expect(bool condition, const char *label) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", label);
        std::fflush(stderr);
        std::_Exit(1);
    }
}

inline void finishesWithin(const char *label, std::function<void()> action) {
    auto done = std::make_shared<std::promise<void>>();
    auto future = done->get_future();
    std::thread([done, action = std::move(action)] {
        action();
        done->set_value();
    }).detach();
    expect(future.wait_for(std::chrono::seconds(10)) == std::future_status::ready, label);
}

inline void eventually(const char *label, const std::function<bool()> &condition) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!condition()) {
        expect(std::chrono::steady_clock::now() < deadline, label);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

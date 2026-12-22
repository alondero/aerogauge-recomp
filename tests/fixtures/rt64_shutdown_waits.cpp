#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "delayed_flag.h"

struct FrameCounters {
    uint32_t presented = 0, available = 0, count = 0;
    bool skipped = false;
};
struct SharedResources {
    std::mutex interpolatedMutex;
    std::condition_variable interpolatedCondition;
    FrameCounters interpolatedFrames[2];
    uint32_t interpolatedFramesIndex = 0;
};

struct Slot {};

struct PresentQueue {
    struct { SharedResources *sharedResources = nullptr; } ext;
    std::mutex cursorMutex, presentIdMutex;
    std::condition_variable cursorCondition, barrierCondition, presentIdCondition;
    DelayedFlag presentThreadRunning = true;
    uint64_t presentId = 0;
    std::vector<Slot> presents = std::vector<Slot>(4);
    int threadCursor = 0, writeCursor = 0, barrierCursor = 1;
    void stop();
    void advanceToNextPresent();
    void waitForCursor() {
        @PRESENT_CURSOR_WAIT@
    }
    void waitForPresentId(uint64_t waitId);
    bool waitForFrame(FrameCounters &frameCounters, uint32_t targetIndex) {
        bool proceeded = false;
        [&] {
            @PRESENT_FRAME_WAIT@
            proceeded = true;
        }();
        return proceeded;
    }
};

struct WorkloadQueue {
    struct { SharedResources *sharedResources = nullptr; } ext;
    std::mutex cursorMutex, idleMutex, workloadIdMutex;
    std::condition_variable cursorCondition, barrierCondition, idleCondition, workloadIdCondition;
    DelayedFlag threadsRunning = true;
    uint64_t workloadId = 0;
    std::vector<Slot> workloads = std::vector<Slot>(4);
    int threadCursor = 0, writeCursor = 0, barrierCursor = 1;
    bool idleActive = false;
    void stop();
    void advanceToNextWorkload();
    void waitForCursor() {
        @WORKLOAD_CURSOR_WAIT@
    }
    void waitForIdleWork() {
        @IDLE_WAIT@
    }
    void waitForWorkloadId(uint64_t waitId);
    bool waitForConfiguration() {
        bool proceeded = false;
        [&] {
            {
                @CONFIGURATION_FRAME_WAIT@
            proceeded = true;
        }();
        return proceeded;
    }
    bool waitForSameCounters(FrameCounters &prevFrameCounters) {
        bool proceeded = false;
        [&] {
            @SAME_COUNTERS_WAIT@
            proceeded = true;
        }();
        return proceeded;
    }
    bool waitForTarget(FrameCounters &prevFrameCounters, uint32_t targetIndex) {
        bool proceeded = false, frameReduction = false;
        [&] {
            @TARGET_WAIT@
            proceeded = true;
        }();
        return proceeded;
    }
};

@PRODUCTION_METHODS@

static void blocksUntil(const char *label, std::function<bool()> wait, bool expected, std::function<void()> release) {
    auto finished = std::make_shared<std::atomic<bool>>(false);
    auto outcome = std::make_shared<std::atomic<bool>>(false);
    flagReadsStarted = 0;
    delayFlagReads = true;
    std::thread([=] {
        *outcome = wait();
        *finished = true;
    }).detach();
    eventually("waiter never evaluated its predicate", [] { return flagReadsStarted > 0; });
    expect(!*finished, "waiter returned before its event or a stop");
    finishesWithin("stop or progress never completed", release);
    eventually(label, [=] { return finished->load(); });
    delayFlagReads = false;
    expect(*outcome == expected, expected ? "a satisfied wait must let the caller continue"
                                          : "a wait ended by shutdown must not let the caller touch the frame");
}

int main(int argc, char **argv) {
    const std::string scenario = argc == 2 ? argv[1] : "";
    static SharedResources shared;
    static PresentQueue present;
    static WorkloadQueue workload;
    present.ext.sharedResources = &shared;
    workload.ext.sharedResources = &shared;
    FrameCounters &frames = shared.interpolatedFrames[0];
    const auto advance = [&](auto change) {
        return [&frames, change] {
            { const std::scoped_lock lock(shared.interpolatedMutex); change(frames); }
            shared.interpolatedCondition.notify_all();
        };
    };
    const auto stopPresent = [] { present.stop(); };
    const auto stopWorkload = [] { workload.stop(); };

    if (scenario == "present-id") {
        blocksUntil("present id waiter slept through shutdown", [] { present.waitForPresentId(1); return true; }, true, stopPresent);
    } else if (scenario == "workload-id") {
        blocksUntil("workload id waiter slept through shutdown", [] { workload.waitForWorkloadId(1); return true; }, true, stopWorkload);
    } else if (scenario == "present-id-reached") {
        blocksUntil("present id waiter missed its id", [] { present.waitForPresentId(1); return true; }, true, [] {
            { const std::scoped_lock lock(present.presentIdMutex); present.presentId = 1; }
            present.presentIdCondition.notify_all();
        });
    } else if (scenario == "workload-id-reached") {
        blocksUntil("workload id waiter missed its id", [] { workload.waitForWorkloadId(1); return true; }, true, [] {
            { const std::scoped_lock lock(workload.workloadIdMutex); workload.workloadId = 1; }
            workload.workloadIdCondition.notify_all();
        });
    } else if (scenario == "present-frame") {
        const auto wait = [&] { return present.waitForFrame(frames, 0); };
        blocksUntil("frame waiter missed an available frame", wait, true, advance([](FrameCounters &f) { f.available = 1; }));
        frames = {};
        blocksUntil("frame waiter missed a skipped workload", wait, true, advance([](FrameCounters &f) { f.skipped = true; }));
        frames = {};
        blocksUntil("frame waiter slept through shutdown", wait, false, stopPresent);
    } else if (scenario == "configuration") {
        const auto wait = [] { return workload.waitForConfiguration(); };
        frames.available = 2;
        blocksUntil("configuration change missed the last presented frame", wait, true, advance([](FrameCounters &f) { f.presented = 2; }));
        frames.presented = 1;
        blocksUntil("configuration change slept through shutdown", wait, false, stopWorkload);
    } else if (scenario == "same-counters") {
        const auto wait = [&] { return workload.waitForSameCounters(frames); };
        frames.available = 2;
        expect(wait(), "counters that never presented must not block");
        frames.presented = 1;
        blocksUntil("render thread missed the last presented frame", wait, true, advance([](FrameCounters &f) { f.presented = 2; }));
        frames.presented = 1;
        blocksUntil("render thread slept through shutdown", wait, false, stopWorkload);
    } else if (scenario == "target") {
        const auto wait = [&] { return workload.waitForTarget(frames, 1); };
        frames.presented = 1;
        blocksUntil("render thread missed its target", wait, true, advance([](FrameCounters &f) { f.presented = 2; }));
        frames.presented = 1;
        blocksUntil("target waiter slept through shutdown", wait, false, stopWorkload);
    } else if (scenario == "present-cursor") {
        blocksUntil("present thread missed a new present", [] { present.waitForCursor(); return true; }, true, [] {
            { const std::scoped_lock lock(present.cursorMutex); present.writeCursor = 1; }
            present.cursorCondition.notify_all();
        });
        present.writeCursor = 0;
        blocksUntil("present thread slept through shutdown", [] { present.waitForCursor(); return true; }, true, stopPresent);
    } else if (scenario == "workload-cursor") {
        blocksUntil("render thread missed a new workload", [] { workload.waitForCursor(); return true; }, true, [] {
            { const std::scoped_lock lock(workload.cursorMutex); workload.writeCursor = 1; }
            workload.cursorCondition.notify_all();
        });
        workload.writeCursor = 0;
        blocksUntil("render thread slept through shutdown", [] { workload.waitForCursor(); return true; }, true, stopWorkload);
    } else if (scenario == "idle") {
        blocksUntil("idle thread missed its activation", [] { workload.waitForIdleWork(); return true; }, true, [] {
            { const std::scoped_lock lock(workload.idleMutex); workload.idleActive = true; }
            workload.idleCondition.notify_all();
        });
        workload.idleActive = false;
        blocksUntil("idle thread slept through shutdown", [] { workload.waitForIdleWork(); return true; }, true, stopWorkload);
    } else if (scenario == "present-barrier") {
        blocksUntil("present producer slept through shutdown", [] { present.advanceToNextPresent(); return true; }, true, stopPresent);
    } else if (scenario == "workload-barrier") {
        blocksUntil("workload producer slept through shutdown", [] { workload.advanceToNextWorkload(); return true; }, true, stopWorkload);
    } else {
        return 2;
    }
    std::_Exit(0);
}

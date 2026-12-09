#include <atomic>
#include <cstdio>
#include <thread>

static std::atomic<int> marker_seen_by_destructor{-1};

static thread_local int marker = 0;

struct Probe {
    int value = 7;
    ~Probe() { marker_seen_by_destructor.store(marker); }
};

static thread_local Probe probe;

int main() {
    std::thread worker([] {
        marker = 42;
        probe.value = 8;
    });
    worker.join();
    const int seen = marker_seen_by_destructor.load();
    std::printf("%s\n", seen == 42 ? "live" : seen == 0 ? "released" : "unknown");
    return 0;
}

// Report whether a thread's thread_local storage is still live while the C++
// destructors of its thread_local objects run at thread exit.
//
// The worker sets a trivially destructible thread_local marker and constructs
// a thread_local object with a destructor. That destructor reads the marker.
// When the storage is still live it reads 42. When the toolchain has already
// released the thread's emulated TLS block (GCC bug 80816 with MinGW-w64
// winpthreads), the read re-creates the storage and sees 0, and the object
// whose destructor is running already lives in freed memory.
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

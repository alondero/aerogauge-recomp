// Report whether thread_local destructors see live thread storage when built
// with src/aero_thread_exit.c and -Wl,--wrap=__cxa_thread_atexit.
//
// Each worker sets a trivially destructible thread_local marker and touches a
// thread_local Probe. Probe's destructor reads the marker, and on the
// std::thread worker it also touches a second thread_local for the first time,
// whose destructor reads the marker too. 42 means the storage was live; 0
// means the thread's emulated TLS had already been released and the read
// re-created it.
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <thread>

static std::atomic<int> seen_std_thread{-1};
static std::atomic<int> seen_nested{-1};
static std::atomic<int> seen_native{-1};

static thread_local int marker = 0;

struct Late {
    std::atomic<int>* out = nullptr;
    ~Late() {
        if (out != nullptr) out->store(marker);
    }
};

static thread_local Late late;

struct Probe {
    std::atomic<int>* out = nullptr;
    std::atomic<int>* nested_out = nullptr;
    ~Probe() {
        if (out != nullptr) out->store(marker);
        if (nested_out != nullptr) late.out = nested_out;
    }
};

static thread_local Probe probe;

static DWORD WINAPI native_worker(LPVOID) {
    marker = 42;
    probe.out = &seen_native;
    return 0;
}

static const char* describe(int seen) {
    return seen == 42 ? "live" : seen == 0 ? "released" : seen == -1 ? "not-run" : "unknown";
}

int main() {
    std::thread worker([] {
        marker = 42;
        probe.out = &seen_std_thread;
        probe.nested_out = &seen_nested;
    });
    worker.join();

    HANDLE native = CreateThread(nullptr, 0, native_worker, nullptr, 0, nullptr);
    if (native == nullptr) return 1;
    WaitForSingleObject(native, INFINITE);
    CloseHandle(native);

    std::printf("std::thread=%s nested=%s native=%s\n", describe(seen_std_thread.load()),
                describe(seen_nested.load()), describe(seen_native.load()));
    return 0;
}

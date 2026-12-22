#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "ultramodern/main_thread.hpp"

using namespace std::chrono_literals;
#define PTR(type) int32_t

static void expect(bool condition, const char* label) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", label);
        std::fflush(stderr);
        std::_Exit(1);
    }
}

namespace moodycamel {
struct LightweightSemaphore {
    std::mutex mutex;
    std::condition_variable changed;
    int count = 0;
    std::atomic<bool> waited = false;
    void signal() {
        { std::lock_guard lock(mutex); ++count; }
        changed.notify_all();
    }
    void wait() {
        std::unique_lock lock(mutex);
        waited = true;
        changed.wait(lock, [this] { return count > 0; });
        --count;
    }
};
}

template<typename T>
struct Queue {
    std::mutex mutex;
    std::condition_variable changed;
    std::deque<T> items;
    std::atomic<int> empty_wakes = 0;
    void enqueue(T item) {
        { std::lock_guard lock(mutex); items.push_back(std::move(item)); }
        changed.notify_all();
    }
    void wait_dequeue(T& item) {
        std::unique_lock lock(mutex);
        changed.wait(lock, [this] { return !items.empty(); });
        item = std::move(items.front());
        items.pop_front();
    }
    template<typename Duration>
    bool wait_dequeue_timed(T& item, Duration timeout) {
        std::unique_lock lock(mutex);
        if (!changed.wait_for(lock, timeout, [this] { return !items.empty(); })) {
            ++empty_wakes;
            return false;
        }
        item = std::move(items.front());
        items.pop_front();
        return true;
    }
    bool try_dequeue(T& item) { return wait_dequeue_timed(item, 0ms); }
};

struct OSTask { struct { int32_t data_ptr; } t; };
struct SpTaskAction { OSTask task; };
struct ScreenUpdateAction { int regs; };
struct UpdateConfigAction {};
struct DummyWorkloadAction { int32_t fb_address; };
struct StopGraphicsAction {};
using Action = std::variant<SpTaskAction, ScreenUpdateAction, UpdateConfigAction, DummyWorkloadAction, StopGraphicsAction>;

static std::mutex log_mutex;
static std::vector<std::string> calls;
static void record(const char* call) {
    std::lock_guard lock(log_mutex);
    calls.push_back(call);
}

static std::atomic<bool> exited = false;
static std::atomic<int> renderer_chosen_api, renderer_setup_result, display_refresh_rate;
static std::atomic<float> resolution_scale;
static std::atomic<uint64_t> lambo_vi_ticks, lambo_dp_armed_at_tick;
static std::atomic<bool> lambo_dp_pending;
static struct { void (*gfx_init_callback)() = nullptr; } events_callbacks;
static moodycamel::LightweightSemaphore graphics_shutdown_ready;
static struct {
    struct { std::thread thread; int update_screen_regs; } vi;
    struct { std::thread gfx_thread, task_thread; } sp;
    Queue<Action> action_queue;
    Queue<OSTask*> sp_task_queue;
} events_context;

static void sp_complete() {}
namespace ultramodern {
enum class ThreadPriority { Normal };
void set_native_thread_name(const char*) {}
void set_native_thread_priority(ThreadPriority) {}
bool is_game_started() { return true; }
void measure_input_latency() {}
void join_event_threads();
void quit();
namespace rsp { void init() {} }
namespace extensions {
void on_displaylist_submitted(int32_t) {}
void on_displaylist_parsed(int32_t) {}
void on_displaylist_completed(int32_t) {}
}
namespace renderer {
struct WindowHandle {};
struct GraphicsConfig { bool developer_mode = false; };
GraphicsConfig get_graphics_config() { return {}; }
struct Context {
    int get_chosen_api() { return 0; }
    bool valid() { return true; }
    int get_setup_result() { return 0; }
    void enable_instant_present() {}
    void send_dl(const OSTask*) { record("display list"); }
    void update_screen() { record("screen"); }
    int get_display_framerate() { return 60; }
    float get_resolution_scale() { return 1.0f; }
    bool update_config(const GraphicsConfig&, const GraphicsConfig&) { return false; }
    void send_dummy_workload(int32_t) {}
    void shutdown() { record("renderer shutdown"); }
};
std::unique_ptr<Context> create_render_context(uint8_t*, WindowHandle, bool) { return std::make_unique<Context>(); }
}
}

enum class GameStatus { None, Running, Quit };
static std::atomic<GameStatus> game_status = GameStatus::None;
static std::mutex current_game_mutex;
static std::optional<std::u8string> current_game;
static std::string current_game_mode_id;
namespace recomp { void start_game(const std::u8string& game_id, const std::string& game_mode_id); }
namespace mods { void set_latest_game_mode_id(const std::string&) {} }

@PRODUCTION_EVENTS@
@PRODUCTION_WAKES@

struct {
    std::chrono::steady_clock::duration main_thread_input_deadline;
} cfg;
static std::function<void()> on_update;
static void main_loop() {
    struct { void (*update_gfx)(int) = [](int) { on_update(); }; } gfx_callbacks;
    const int gfx_data = 0;
    @PRODUCTION_MAIN_LOOP@
}

static void finishes(const char* label, std::function<void()> action) {
    auto done = std::make_shared<std::promise<void>>();
    auto future = done->get_future();
    std::thread([=] { action(); done->set_value(); }).detach();
    expect(future.wait_for(10s) == std::future_status::ready, label);
}

static void graphics() {
    moodycamel::LightweightSemaphore ready;
    events_context.sp.gfx_thread = std::thread(gfx_thread_func, nullptr, &ready, ultramodern::renderer::WindowHandle{});
    events_context.vi.thread = std::thread([] {});
    events_context.sp.task_thread = std::thread([] {
        OSTask* task;
        events_context.sp_task_queue.wait_dequeue(task);
        expect(task == nullptr, "the task thread did not get its exit request");
    });
    ready.wait();
    std::this_thread::sleep_for(60ms);
    expect(events_context.action_queue.empty_wakes == 0, "the idle graphics thread polled its queue");

    events_context.action_queue.enqueue(ScreenUpdateAction{});
    events_context.action_queue.enqueue(SpTaskAction{});
    std::thread release([] {
        const auto deadline = std::chrono::steady_clock::now() + 5s;
        while (!graphics_shutdown_ready.waited && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(1ms);
        record("main loop finished");
        graphics_shutdown_ready.signal();
    });
    finishes("joining never stopped the idle graphics thread", [] { ultramodern::join_event_threads(); });
    release.join();
    expect(calls == std::vector<std::string>{"screen", "display list", "main loop finished", "renderer shutdown"},
           "queued work, main-loop exit and renderer shutdown ran out of order");
}

static void cadence() {
    cfg.main_thread_input_deadline = 10ms;
    int updates = 0;
    std::chrono::steady_clock::time_point stalled_until;
    int after_stall = 0;
    on_update = [&] {
        ++updates;
        if (updates == 10) {
            std::this_thread::sleep_for(200ms);
            stalled_until = std::chrono::steady_clock::now();
        }
        if (updates > 10 && std::chrono::steady_clock::now() - stalled_until < 45ms) ++after_stall;
        if (updates == 25) exited = true;
    };
    const auto start = std::chrono::steady_clock::now();
    main_loop();
    const auto elapsed = std::chrono::steady_clock::now() - start;
    expect(elapsed >= 300ms, "the idle main loop ran ahead of its input deadline");
    expect(elapsed < 10s, "the main loop missed its input deadlines");
    expect(after_stall <= 6, "the main loop replayed the deadlines it missed");
}

static void wakes() {
    cfg.main_thread_input_deadline = 1h;
    std::atomic<int> updates = 0;
    on_update = [&] { ++updates; };
    std::thread loop(main_loop);
    const auto reaches = [&](int count, const char* label) {
        const auto deadline = std::chrono::steady_clock::now() + 10s;
        while (updates < count) {
            expect(std::chrono::steady_clock::now() < deadline, label);
            std::this_thread::sleep_for(1ms);
        }
    };
    reaches(1, "the main loop never ran");
    recomp::start_game(u8"game", "mode");
    reaches(2, "starting a game did not wake the main loop");
    finishes("quitting did not wake the main loop", [&] { ultramodern::quit(); loop.join(); });
}

int main(int argc, char** argv) {
    const std::string scenario = argc == 2 ? argv[1] : "";
    if (scenario == "graphics") graphics();
    else if (scenario == "cadence") cadence();
    else if (scenario == "wakes") wakes();
    else return 2;
    std::_Exit(0);
}

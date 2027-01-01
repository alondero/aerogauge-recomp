#include "aero_haptics.h"
#include "aero_pak.h"
#include "aero_region.h"
#include "aero_startup.h"


#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "librecomp/game.hpp"
#include "librecomp/mods.hpp"
#include "librecomp/rsp.hpp"
#include "ultramodern/ultramodern.hpp"
#include "ultramodern/events.hpp"
#include "ultramodern/error_handling.hpp"
#include "ultramodern/renderer_context.hpp"
#include "ultramodern/input.hpp"
#include "ultramodern/shutdown.hpp"

#include <limits>

#include <unordered_map>
#include <SDL.h>
#if defined(_WIN32)
#include <SDL_syswm.h>
#include <shellapi.h>
#include <windows.h>
#endif
#include "aero_rt64.h"
#include "aero_audio.h"
#include "aero_music_player.h"
#include "aero_cli.h"
#include "aero_config.h"
#include "aero_mods.h"
#include "aero_texture_pack.h"
#include "aero_menu.h"
#include "aero_session_input.h"
#include "aero_input.h"
#include "aero_gyro_sdl.h"
#include "aero_input_cadence.h"
#include "aero_replay_runtime.h"
#include "aero_harness_report.h"
#include "aero_render_health.h"
#include "aero_devkeys.h"
#include "aero_crash.h"
#include "aero_log.h"
#include "aero_paths.h"
#include "aero_controller_db.h"
#include "aero_rom_desktop.h"
#include "recompinput/input_events.h"
#include "recompinput/input_binding.h"
#include "recompinput/input_state.h"
#include "recompinput/profiles.h"
#include "recompinput/players.h"
#if defined(__ANDROID__)
#include "android/aero_android.h"
#elif defined(__PROSPERO__)
#include "../ps5/platform.h"
#endif
#include "aero_guest_functions.h"
#include "aero_guest_globals.h"
#include "aero_race_layout.h"
extern "C" void osViSwapBuffer(uint8_t* rdram, int32_t frameBufPtr);
extern "C" void osViSetMode(uint8_t* rdram, int32_t mode_);

extern "C" void aero_start_program(uint8_t* rdram, recomp_context* ctx);
#ifdef AERO_JAPAN_SUPPORT
extern "C" {
int aero_japan = 0;
}
void register_overlays_jp();
#endif
extern "C" void aero_warp_request(int track0, int craft);
extern "C" int aero_warp_applied(void);
extern "C" int aero_warp_track(void);
extern "C" int aero_warp_craft(void);
extern "C" int aero_warp_failed(void);

extern "C" void aero_savestate_request_save(void);
extern "C" void aero_savestate_request_load(void);

void register_overlays();
namespace headless {
std::unique_ptr<ultramodern::renderer::RendererContext>
create_render_context(uint8_t* rdram, ultramodern::renderer::WindowHandle window_handle, bool developer_mode);
int run_lighting_selftest();
}

static std::atomic<int>  g_threads{0};
static std::atomic<int>  g_vis{0};
static std::atomic<bool> g_first_vi{false};
static std::atomic<int>  g_max_state{0};
static std::atomic<int>  g_swaps{0};
static std::atomic<int>  g_loaded_track{0};
static std::array<SDL_GameController*, 2> g_pads{};
static std::atomic<bool> g_window_close_requested{false};
static std::mutex g_startup_mode_mutex;
static std::condition_variable g_startup_mode_changed;
static std::optional<aero::startup::Mode> g_startup_mode;
static void resolve_startup_mode(aero::startup::Mode mode) {
    {
        std::lock_guard lock(g_startup_mode_mutex);
        g_startup_mode = mode;
    }
    g_startup_mode_changed.notify_all();
}
static std::atomic<bool> g_menu_toggle_requested{false};
static constexpr size_t kScancodeWords = (SDL_NUM_SCANCODES + 63) / 64;
static std::mutex g_menu_toggle_bindings_mutex;
static std::array<uint64_t, kScancodeWords> g_custom_keyboard_toggle_scancodes{};
static uint32_t g_fallback_controller_toggle_buttons = 0;
static std::unordered_map<SDL_JoystickID, uint32_t> g_custom_controller_toggle_buttons;
static std::atomic<bool> g_fullscreen_requested{false};
#if defined(__ANDROID__)
static std::atomic<bool> g_android_back_requested{false};
#endif
static std::mutex g_removed_controller_mutex;
static std::vector<SDL_GameController*> g_removed_controllers;

static int quit_after_vis() {
    if (const char* e = std::getenv("AERO_MODERN_MAX_VIS")) {
        int v = std::atoi(e);
        if (v > 0) return v;
    }
    if (std::getenv("AERO_CRASH_TEST")) return std::numeric_limits<int>::max();
    return aero_rt64::enabled() ? std::numeric_limits<int>::max() : 120;
}
static const int kQuitAfterVis = quit_after_vis();

static int watchdog_seconds() {
    return std::max(30, kQuitAfterVis / 10 + 5);
}

static uint8_t* g_aero_rdram = nullptr;

extern "C" void aero_mem_violation(uint64_t host_index, uint64_t reg, uint64_t offset, const void* caller) {
    static std::atomic<int> violations{0};
    const int n = violations.fetch_add(1);
    if (n >= 40) return;
    AERO_LOG_WARN("probe", "WILD guest access index=0x%llx reg=0x%llx off=0x%llx caller=%p\n",
                  (unsigned long long)host_index, (unsigned long long)reg, (unsigned long long)offset, caller);
    if (n == 39) AERO_LOG_WARN("probe", "further violations suppressed\n");
    aero_log_flush();
}

static void probe_guest_memory(uint8_t* rdram) {
    static const uint32_t windows[] = {0x1000u, 0x7FF000u, 0x4000000u, 0x10000000u, 0x1F000000u};
    for (uint32_t off : windows) {
        uint8_t* p = rdram + off;
        uint8_t saved[16];
        memcpy(saved, p, 16);
        for (int i = 0; i < 16; i++) p[i] = (uint8_t)(0xA0 + i);
        bool ok = true;
        for (int i = 0; i < 16; i++) ok = ok && p[i] == (uint8_t)(0xA0 + i);
        memcpy(p, saved, 16);
        AERO_LOG_INFO("probe", "mem window 0x%08x: %s\n", off, ok ? "RW-ok" : "BROKEN");
    }
}

static void on_init_cb(uint8_t* rdram, recomp_context*) {
    g_aero_rdram = rdram;
    aero::session_input::attach_memory(rdram);
    fprintf(stderr, "stderr-probe: visible in console.log if captured\n");
    fflush(stderr);
    AERO_LOG_INFO("probe", "rdram base %p\n", (void*)rdram);
    probe_guest_memory(rdram);
    aero_log_flush();
    AERO_LOG_INFO("probe", "init complete; entering aero_start_program @ 0x%08x\n",
                  AERO_ENTRY(aero_start_program));
}

static void thread_create_cb(uint8_t*, recomp_context*) {
    int n = ++g_threads;
    if (n <= 12) AERO_LOG_INFO("probe", "game thread #%d started (osCreateThread)\n", n);
}

extern "C" void aero_flush_eeprom();

static void print_boot_summary() {
    AERO_LOG_INFO("probe", "boot summary; threads=%d vis=%d first_vi=%d max_state=%d swaps=%d\n",
                 g_threads.load(), g_vis.load(), (int)g_first_vi.load(), g_max_state.load(),
                 g_swaps.load());
    std::fflush(nullptr);
}


static aero::harness::Snapshot harness_snapshot() {
    aero::harness::Snapshot snapshot;
    snapshot.threads = g_threads.load();
    snapshot.vis = g_vis.load();
    snapshot.first_vi = g_first_vi.load();
    snapshot.max_state = g_max_state.load();
    snapshot.swaps = g_swaps.load();
    snapshot.loaded_track = g_loaded_track.load();
    return snapshot;
}

static aero::harness::WarpReport harness_warp_report() {
    aero::harness::WarpReport warp;
    const char* requested = std::getenv("AERO_WARP");
    warp.requested = requested != nullptr && requested[0] != '\0';
    warp.applied = aero_warp_applied() != 0;
    warp.failed = aero_warp_failed() != 0;
    warp.track = aero_warp_track();
    warp.craft = aero_warp_craft();
    return warp;
}

static aero::harness::Outcome write_harness_result(const char* reason, int exit_code) {
    const aero::harness::Outcome outcome = aero::harness::finalize_outcome(reason, exit_code);
    aero::harness::write_result(harness_snapshot(), harness_warp_report(), outcome);
    return outcome;
}

[[noreturn]] static void boot_summary_and_exit() {
    aero_flush_eeprom();
    aero::config::flush_config_writes();
    print_boot_summary();
    const bool booted = g_first_vi.load();
    const auto outcome = write_harness_result(booted ? "max_vis" : "boot_timeout", booted ? 0 : 2);
    aero_log_flush();
    std::_Exit(outcome.exit_code);
}

[[noreturn]] static void harness_summary_and_exit(const char* reason, int exit_code) {
    aero_flush_eeprom();
    aero::config::flush_config_writes();
    print_boot_summary();
    const auto outcome = write_harness_result(reason, exit_code);
    aero_log_flush();
    std::fflush(nullptr);
    std::_Exit(outcome.exit_code);
}

static std::atomic<bool> g_quit_requested{false};

static void request_quit() {
    g_quit_requested.store(true, std::memory_order_release);
    ultramodern::main_thread::wake();
}

static std::chrono::milliseconds guest_join_timeout() {
    if (const char* e = std::getenv("AERO_SHUTDOWN_JOIN_MS")) {
        const long value = std::strtol(e, nullptr, 10);
        if (value > 0) return std::chrono::milliseconds{value};
    }
    return std::chrono::seconds{5};
}

static void coordinated_shutdown() {
    ultramodern::shutdown::request();

    aero_flush_eeprom();
    aero::config::flush_config_writes();

    const int remaining = ultramodern::shutdown::join_threads(guest_join_timeout());
    if (remaining != 0) {
        AERO_LOG_WARN("shutdown", "%d guest thread(s) did not stop within the deadline; "
                     "using the bounded exit\n", remaining);
        std::fflush(nullptr);
        boot_summary_and_exit();
    }
    AERO_LOG_INFO("shutdown", "guest threads joined\n");

    ultramodern::quit();
}



static void state_probe() {
    uint8_t* rdram = g_aero_rdram;
    if (rdram == nullptr) return;
    auto w32 = [&](uint32_t a) -> uint32_t {
        return *(uint32_t*)(rdram + ((a & ~3u) - (uint32_t)RDRAM_SEGMENT));
    };
    auto b8 = [&](uint32_t a) -> uint32_t {
        return (w32(a & ~3u) >> (24 - 8 * (a & 3u))) & 0xFF;
    };
    uint32_t scene = w32(SCENE_CURRENT), req = w32(SCENE_REQUESTED);
    uint32_t phase = w32(SCENE_PHASE), mode = b8(RACE_SETUP + SETUP_MODE);
    static uint32_t last[4] = { ~0u, ~0u, ~0u, ~0u };
    if (scene != last[0] || req != last[1] || phase != last[2] || mode != last[3]) {
        AERO_LOG_INFO("state", "vi=%d  scene=%u req=%u phase=%u race_mode=%u\n",
                     g_vis.load(), scene, req, phase, mode);
        last[0] = scene; last[1] = req; last[2] = phase; last[3] = mode;
    }
    if ((int)scene > g_max_state.load() && scene < 64) g_max_state.store((int)scene);
    if (scene == SCENE_RACE) {
        const uint32_t track = b8(RACE_SETUP + SETUP_COURSE);
        if (track < COURSE_COUNT) g_loaded_track.store((int)track + 1);
        const std::array<uint32_t, 4> race = {
            b8(RACE_STATE + RACE_CAR_COUNT), b8(RACE_SETUP + SETUP_START_POSITION), b8(RACE_STATE + RACE_LAPS), mode};
        static std::array<uint32_t, 4> last_race{};
        if (phase == PHASE_COUNTDOWN && race != last_race) {
            last_race = race;
            AERO_LOG_INFO("state", "race started: cars=%u start=%u laps=%u race_mode=%u\n",
                         race[0], race[1], race[2], race[3]);
        }
    }
}

static void menu_probe() {
    return;
}

static void pace_probe(int vi_n) {
    static uint32_t s_last_origin = 0;
    const ultramodern::renderer::ViRegs* vr = ultramodern::renderer::get_vi_regs();
    if (vr == nullptr) return;
    uint32_t origin = vr->VI_ORIGIN_REG;
    if (origin != s_last_origin) {
        s_last_origin = origin;
        int s = ++g_swaps;
        if (s <= 8 || (aero::config::harness_log() && (s % 256) == 0))
            AERO_LOG_DEBUG("probe", "fb swap #%d -> VI_ORIGIN=0x%08x (vi=%d)\n",
                         s, origin, vi_n);
    }
}

extern "C" void lambo_thread_trace_dump(int vi);
static void warp_at_probe(int vi_n) {
    static int at = -1, track = 0, craft = 0;
    if (at == -1) {
        at = 0;
        if (const char* e = std::getenv("AERO_WARP_AT")) {
            if (std::sscanf(e, "%d:%d:%d", &at, &track, &craft) < 2 || track < 1 || track > 6) {
                AERO_LOG_WARN("warp", "AERO_WARP_AT=%s invalid: vi:track[:craft]\n", e);
                at = 0;
            }
        }
    }
    if (at > 0 && vi_n == at) aero_warp_request(track - 1, craft - 1);
}

static void vi_pace_probe() {
    static FILE* f = aero::config::open_frame_log(".vi");
    if (f == nullptr) return;
    using clock = std::chrono::steady_clock;
    static const auto t0 = clock::now();
    static clock::time_point last{};
    const auto now = clock::now();
    if (last.time_since_epoch().count() != 0) {
        double gap = std::chrono::duration<double, std::milli>(now - last).count();
        if (gap > 25.0) {
            std::fprintf(f, "[vi-pace] t=%.1f VI tick gap=%.2fms\n",
                         std::chrono::duration<double, std::milli>(now - t0).count(), gap);
            std::fflush(f);
        }
    }
    last = now;
}

static void render_health_probe() {
    if (const auto health = aero::render_health::monitor().tick(g_swaps.load())) {
        const std::string text = aero::render_health::format(*health);
        if (health->recovered) AERO_LOG_INFO("render", "%s\n", text.c_str());
        else AERO_LOG_WARN("render", "%s\n", text.c_str());
    }
}

static void vi_cb() {
    vi_pace_probe();
    state_probe();
    menu_probe();
    int n = ++g_vis;
    aero::session_input::run_script(n);
    warp_at_probe(n);
    pace_probe(n);
    render_health_probe();
    if ((n % 50) == 0) lambo_thread_trace_dump(n);
    if (!g_first_vi.exchange(true)) AERO_LOG_INFO("probe", "FIRST VI retrace\n");
    if (aero::replay_runtime::should_exit()) {
        const auto replay = aero::replay_runtime::status();
        const std::string reason = aero::replay_runtime::terminal_reason();
        harness_summary_and_exit(reason.empty() ? "replay_failed" : reason.c_str(), replay.failed ? 3 : 0);
    }
    if (n == kQuitAfterVis) {
        AERO_LOG_INFO("probe", "reached %d VIs; quitting\n", n);
        boot_summary_and_exit();
    }
}

RspExitReason aspMain(uint8_t* rdram, uint32_t ucode_addr);

static RspUcodeFunc* get_rsp_microcode_stub(const OSTask* task) {
    if (task->t.type == 2) return aspMain;
    static std::atomic<bool> logged{false};
    if (!logged.exchange(true))
        AERO_LOG_WARN("probe", "get_rsp_microcode: unhandled task type %u -> nullptr\n",
                     (unsigned)task->t.type);
    return nullptr;
}

static void message_box_stub(const char* msg) {
    AERO_LOG_INFO("probe", "message_box: %s\n", msg);
    if (msg && std::strncmp(msg, "Error loading mods:", 19) == 0) {
        aero::mods::discard_failed_load();
        aero::menu::report_mod_load_error(msg);
    }
}

static void sample_input();
static void refresh_menu_toggle_bindings();
static void developer_input_tick();
static void release_removed_controllers();
static void release_all_controller_handles();
static void close_detached_rumble_controller();
static void refresh_rumble_controller();
static void rumble_apply();
static int sdl_event_filter(void*, SDL_Event*);

static SDL_Window* g_port_window = nullptr;

static void set_application_icon(SDL_Window* window) {
#if !defined(__ANDROID__) && !defined(__PROSPERO__)
    char* base_path = SDL_GetBasePath();
    if (base_path == nullptr) {
        AERO_LOG_WARN("window", "SDL_GetBasePath failed while locating the window icon: %s\n",
                     SDL_GetError());
        return;
    }
    const std::string icon_path = std::string(base_path) + "assets/aerogauge-icon.bmp";
    SDL_free(base_path);

    SDL_Surface* icon = SDL_LoadBMP(icon_path.c_str());
    if (icon == nullptr) {
        AERO_LOG_WARN("window", "Could not load window icon at %s: %s\n",
                     icon_path.c_str(), SDL_GetError());
        return;
    }
    SDL_SetWindowIcon(window, icon);
    SDL_FreeSurface(icon);
#else
    (void)window;
#endif
}

static ultramodern::renderer::WindowHandle create_window_stub(void* ) {
    if (aero_rt64::enabled()) {
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_STEAM, "1");
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
            AERO_LOG_ERROR("rt64", "SDL_InitSubSystem(VIDEO|GAMECONTROLLER) failed: %s -- staying headless\n",
                         SDL_GetError());
            resolve_startup_mode(aero::startup::Mode::AutoStart);
            return ultramodern::renderer::WindowHandle{};
        }
        SDL_SetEventFilter(sdl_event_filter, nullptr);
        aero::controller_db::load_user_mappings(aero::paths::app_data_dir());
        aero::controller_db::queue_startup_controllers();
        uint32_t flags = SDL_WINDOW_RESIZABLE;
#if defined(__ANDROID__)
        flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
#endif
#if defined(__linux__) || defined(__PROSPERO__)
        flags |= SDL_WINDOW_VULKAN;
#endif
        const aero::config::WindowSize win_size = aero::config::window_size();
        if (ultramodern::renderer::get_graphics_config().wm_option ==
            ultramodern::renderer::WindowMode::Fullscreen) {
            flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
        }
        SDL_Window* window = SDL_CreateWindow("AeroGauge",
                                              SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                              win_size.width, win_size.height, flags);
        if (window == nullptr) {
            AERO_LOG_ERROR("rt64", "SDL_CreateWindow failed: %s -- staying headless\n",
                         SDL_GetError());
            resolve_startup_mode(aero::startup::Mode::AutoStart);
            return ultramodern::renderer::WindowHandle{};
        }
        set_application_icon(window);
        aero::menu::attach(window);
        g_port_window = window;
#if defined(__ANDROID__)
        resolve_startup_mode(aero::startup::Mode::AutoStart);
        return ultramodern::renderer::WindowHandle{window};
#elif defined(__linux__) || defined(__PROSPERO__)
        AERO_LOG_INFO("rt64", "SDL window created (%dx%d, Vulkan surface)\n",
                     win_size.width, win_size.height);
        resolve_startup_mode(aero::startup::desktop_mode());
        return ultramodern::renderer::WindowHandle{window};
#elif defined(_WIN32)
        SDL_SysWMinfo wmInfo;
        SDL_VERSION(&wmInfo.version);
        if (SDL_GetWindowWMInfo(window, &wmInfo) != SDL_TRUE) {
            AERO_LOG_ERROR("rt64", "SDL_GetWindowWMInfo failed: %s -- staying headless\n",
                         SDL_GetError());
            SDL_DestroyWindow(window);
            resolve_startup_mode(aero::startup::Mode::AutoStart);
            return ultramodern::renderer::WindowHandle{};
        }
        AERO_LOG_INFO("rt64", "SDL window created (%dx%d, Win32 HWND -> D3D12)\n",
                     win_size.width, win_size.height);
        resolve_startup_mode(aero::startup::desktop_mode());
        return ultramodern::renderer::WindowHandle{wmInfo.info.win.window, GetCurrentThreadId()};
#else
        AERO_LOG_WARN("rt64", "window handle wiring not implemented on this platform\n");
        SDL_DestroyWindow(window);
        resolve_startup_mode(aero::startup::Mode::AutoStart);
        return ultramodern::renderer::WindowHandle{};
#endif
    }
    resolve_startup_mode(aero::startup::Mode::AutoStart);
    return ultramodern::renderer::WindowHandle{};
}

static void update_gfx_stub(void* ) {
    if (g_quit_requested.exchange(false, std::memory_order_acq_rel)) {
        coordinated_shutdown();
        return;
    }
    if (aero_rt64::enabled()) {
        static AeroInputCadence cadence;
        if (!cadence.due(AeroInputCadence::Clock::now())) return;
        aero::menu::update();
        std::vector<SDL_Event> events;
        SDL_Event event;
        while (SDL_PollEvent(&event)) events.push_back(event);
        aero::menu::run_input_update([&events] {
            recompinput::handle_events(events);
            release_removed_controllers();
            close_detached_rumble_controller();
            recompinput::players::restore_controllers();
            refresh_menu_toggle_bindings();
#if defined(__ANDROID__)
            if (g_android_back_requested.exchange(false, std::memory_order_acq_rel)) {
                aero::android::controller_back();
            }

#endif
            if (g_menu_toggle_requested.exchange(false, std::memory_order_acq_rel)) {
                aero::menu::toggle();
            }
            if (g_fullscreen_requested.exchange(false, std::memory_order_acq_rel)) {
                aero::menu::toggle_fullscreen();
            }
            if (g_window_close_requested.exchange(false, std::memory_order_acq_rel)) {
                AERO_LOG_INFO("probe", "window closed; quitting\n");
                release_all_controller_handles();
                aero::menu::update();
                request_quit();
            }
            recompinput::poll_inputs();
            aero::gyro::update();
            sample_input();
            aero::session_input::sample(aero::menu::captures_input());
            developer_input_tick();
            refresh_rumble_controller();
            rumble_apply();
        });
    }
}

static uint16_t g_held_buttons = 0;
static int8_t   g_held_sx = 0, g_held_sy = 0;
static std::atomic<uint64_t> g_after_input_packed{UINT64_MAX};
static uint16_t g_pulse_buttons = 0;
static int      g_pulse_period = 0, g_pulse_duty = 0, g_pulse_start = 0;
static int      g_pulse_count = 0;
static std::vector<AeroInputScriptEvent> g_input_script;
static std::array<std::atomic<uint32_t>, 2> g_input_snapshot{};
static bool is_fixed_keyboard_menu_toggle(const SDL_KeyboardEvent& event) {
    return event.keysym.sym == SDLK_ESCAPE || event.keysym.sym == SDLK_F10 ||
           event.keysym.sym == SDLK_AC_BACK;
}

static bool is_fixed_controller_menu_toggle(const SDL_ControllerButtonEvent& event) {
    return event.button == SDL_CONTROLLER_BUTTON_BACK;
}

static bool is_custom_controller_menu_toggle(const SDL_ControllerButtonEvent& event) {
    if (event.button < 0 || event.button >= 32) return false;
    std::lock_guard lock(g_menu_toggle_bindings_mutex);
    const auto found = g_custom_controller_toggle_buttons.find(event.which);
    const uint32_t buttons = found == g_custom_controller_toggle_buttons.end()
        ? g_fallback_controller_toggle_buttons : found->second;
    return (buttons & (uint32_t(1) << event.button)) != 0;
}

static bool is_custom_keyboard_menu_toggle(const SDL_KeyboardEvent& event) {
    const int scancode = event.keysym.scancode;
    if (scancode < 0 || scancode >= SDL_NUM_SCANCODES) return false;
    const uint64_t mask = uint64_t(1) << (scancode % 64);
    std::lock_guard lock(g_menu_toggle_bindings_mutex);
    return (g_custom_keyboard_toggle_scancodes[scancode / 64] & mask) != 0;
}

static int sdl_event_filter(void*, SDL_Event* event) {
    aero::gyro::notify_event(*event);
#if defined(__ANDROID__)
    aero::android::notify_event(*event);
#endif
    const bool binding = recompinput::binding::is_binding();
    if (event->type == SDL_CONTROLLERDEVICEREMOVED) {
        std::lock_guard lock(g_removed_controller_mutex);
        if (SDL_GameController* controller =
                recompinput::get_controller_from_joystick_id(event->cdevice.which)) {
            if (std::find(g_removed_controllers.begin(), g_removed_controllers.end(), controller) ==
                g_removed_controllers.end()) {
                g_removed_controllers.push_back(controller);
            }
        }
    }
    if (event->type == SDL_QUIT ||
        (event->type == SDL_WINDOWEVENT && event->window.event == SDL_WINDOWEVENT_CLOSE)) {
        g_window_close_requested.store(true, std::memory_order_release);
        return 0;
    }
#if defined(__ANDROID__)
    if (!binding &&
        ((event->type == SDL_CONTROLLERBUTTONDOWN && event->cbutton.button == SDL_CONTROLLER_BUTTON_BACK) ||
         (event->type == SDL_KEYDOWN && !event->key.repeat && event->key.keysym.sym == SDLK_AC_BACK))) {
        g_android_back_requested.store(true, std::memory_order_release);
        return 0;
    }
#endif
    if (!binding &&
        ((event->type == SDL_KEYDOWN && is_fixed_keyboard_menu_toggle(event->key)) ||
         (event->type == SDL_KEYUP && is_fixed_keyboard_menu_toggle(event->key)) ||
         (event->type == SDL_CONTROLLERBUTTONDOWN && is_fixed_controller_menu_toggle(event->cbutton)) ||
         (event->type == SDL_CONTROLLERBUTTONUP && is_fixed_controller_menu_toggle(event->cbutton)))) {
        if ((event->type == SDL_KEYDOWN && !event->key.repeat) ||
            event->type == SDL_CONTROLLERBUTTONDOWN) {
            g_menu_toggle_requested.store(true, std::memory_order_release);
        }
        return 0;
    }
    if (!binding &&
        ((event->type == SDL_KEYDOWN && is_custom_keyboard_menu_toggle(event->key)) ||
         (event->type == SDL_KEYUP && is_custom_keyboard_menu_toggle(event->key)) ||
         (event->type == SDL_CONTROLLERBUTTONDOWN && is_custom_controller_menu_toggle(event->cbutton)) ||
         (event->type == SDL_CONTROLLERBUTTONUP && is_custom_controller_menu_toggle(event->cbutton)))) {
        if ((event->type == SDL_KEYDOWN && !event->key.repeat) ||
            event->type == SDL_CONTROLLERBUTTONDOWN) {
            g_menu_toggle_requested.store(true, std::memory_order_release);
        }
        return 0;
    }
    if (event->type == SDL_KEYDOWN && !event->key.repeat && event->key.keysym.sym == SDLK_F8 &&
        !aero::menu::captures_input()) {
        return 0;
    }
    if (event->type == SDL_KEYDOWN && !event->key.repeat &&
        (event->key.keysym.sym == SDLK_F11 ||
         (event->key.keysym.sym == SDLK_RETURN && (event->key.keysym.mod & KMOD_ALT)))) {
        g_fullscreen_requested.store(true, std::memory_order_release);
        return 0;
    }
    return 1;
}

extern "C" void aero_pak_set_rumble(int on) { aero::haptics::motor(on != 0); }
static void rumble_apply() {
    static std::array<bool, 2> was_on{};
    for (int player = 0; player < 2; ++player) {
        auto* pad = g_pads[player];
        if (pad == nullptr || !SDL_GameControllerGetAttached(pad)) {
            was_on[player] = false;
            continue;
        }
        const auto motors = aero::haptics::sample(player, aero::config::rumble_settings(player));
        const bool on = motors.low != 0 || motors.high != 0;
        if (on || was_on[player])
            SDL_GameControllerRumble(pad, motors.low, motors.high, on ? 150 : 0);
        was_on[player] = on;
    }
}

static void sample_input() {
    for (int player = 0; player < 2; ++player) {
        uint16_t buttons = 0;
        float normalized_x = 0.0f;
        float normalized_y = 0.0f;
#if defined(__ANDROID__)
        int touch_x = 0, touch_y = 0;
        uint16_t touch_buttons = 0;
#endif

        if (!aero::menu::captures_input()) {
            recompinput::profiles::get_n64_input(player, &buttons, &normalized_x, &normalized_y);
#if defined(__ANDROID__)
            if (player == 0) aero::android::sample_touch(touch_buttons, touch_x, touch_y);
#endif
        }

#if defined(__ANDROID__)
        const auto sampled = aero_sample_input(buttons, normalized_x, normalized_y,
                                               touch_buttons, touch_x, touch_y);
#else
        const auto sampled = aero_sample_input(buttons, normalized_x, normalized_y);
#endif
        const auto merged = aero::menu::captures_input() ? sampled :
            aero_merge_gyro(sampled, aero::gyro::steering(player));
        g_input_snapshot[player].store(aero_input_pack(merged.buttons, merged.stick_x, merged.stick_y),
                                      std::memory_order_relaxed);
    }
}

static void refresh_menu_toggle_bindings() {
    std::lock_guard lock(g_menu_toggle_bindings_mutex);
    std::array<uint64_t, kScancodeWords> keyboard{};
    g_custom_controller_toggle_buttons.clear();
    g_fallback_controller_toggle_buttons = 0;
    const bool legacy = recompinput::players::uses_single_player_input();
    for (int player = 0; player < (legacy ? 1 : 2); ++player) {
        const auto device = legacy ? recompinput::InputDevice::COUNT :
            recompinput::players::get_player_input_device(player);
        const int keyboard_profile = legacy ? recompinput::profiles::get_sp_keyboard_profile_index() :
            device == recompinput::InputDevice::Keyboard ?
                recompinput::profiles::get_input_profile_for_player(player, device) : -1;
        if (keyboard_profile >= 0) {
            for (size_t i = 0; i < recompinput::num_bindings_per_input; ++i) {
                const auto field = recompinput::profiles::get_input_binding(
                    keyboard_profile, recompinput::GameInput::TOGGLE_MENU, i);
                if (field.input_type == recompinput::InputType::Keyboard &&
                    field.input_id != SDL_SCANCODE_ESCAPE && field.input_id != SDL_SCANCODE_F10 &&
                    field.input_id >= 0 && field.input_id < SDL_NUM_SCANCODES)
                    keyboard[field.input_id / 64] |= uint64_t(1) << (field.input_id % 64);
            }
        }
        const int controller_profile = legacy ? recompinput::profiles::get_sp_controller_profile_index() :
            device == recompinput::InputDevice::Controller ?
                recompinput::profiles::get_input_profile_for_player(player, device) : -1;
        uint32_t controller_buttons = 0;
        if (controller_profile >= 0) {
            for (size_t i = 0; i < recompinput::num_bindings_per_input; ++i) {
                const auto field = recompinput::profiles::get_input_binding(
                    controller_profile, recompinput::GameInput::TOGGLE_MENU, i);
                if (field.input_type == recompinput::InputType::ControllerDigital &&
                    field.input_id != SDL_CONTROLLER_BUTTON_BACK && field.input_id >= 0 && field.input_id < 32)
                    controller_buttons |= uint32_t(1) << field.input_id;
            }
        }
        if (legacy) g_fallback_controller_toggle_buttons = controller_buttons;
        else if (auto* pad = recompinput::players::get_player(player).controller)
            g_custom_controller_toggle_buttons[SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))] =
                controller_buttons;
    }
    g_custom_keyboard_toggle_scancodes = keyboard;
}

static void developer_input_tick() {
    const Uint8* ks = SDL_GetKeyboardState(nullptr);
    if (ks == nullptr) return;

    aero::devkeys::WarpChord warp_chord;
    warp_chord.ctrl = ks[SDL_SCANCODE_LCTRL] || ks[SDL_SCANCODE_RCTRL];
    warp_chord.shift = ks[SDL_SCANCODE_LSHIFT] || ks[SDL_SCANCODE_RSHIFT];
    for (int i = 0; i < aero::devkeys::kWarpSlots; i++) {
        warp_chord.digit[i] = ks[SDL_SCANCODE_1 + i];
    }
    static aero::devkeys::WarpChordTracker warp_tracker;
    const int warp_track0 = warp_tracker.update(warp_chord);
    if (warp_track0 >= 0) aero_warp_request(warp_track0, -1);

    static Uint8 f7_prev = 0, f8_prev = 0;
    const Uint8 f7 = ks[SDL_SCANCODE_F7], f8 = ks[SDL_SCANCODE_F8];
    if (f7 && !f7_prev) aero_savestate_request_save();
    if (f8 && !f8_prev) aero_savestate_request_load();
    f7_prev = f7;
    f8_prev = f8;
}

static void close_controller_handle_locked(SDL_GameController* controller) {
    if (controller == nullptr) return;
    for (int player = 0; player < 2; ++player) {
        if (controller == g_pads[player]) {
            aero::haptics::stop_player(player);
            g_pads[player] = nullptr;
        }
    }
    recompinput::players::remove_controller(controller);
    if (SDL_Joystick* joystick = SDL_GameControllerGetJoystick(controller))
        recompinput::remove_controller_state(SDL_JoystickInstanceID(joystick));
    SDL_GameControllerClose(controller);
}

static void release_removed_controllers() {
    std::lock_guard lock(g_removed_controller_mutex);
    for (SDL_GameController* controller : g_removed_controllers)
        close_controller_handle_locked(controller);
    g_removed_controllers.clear();
}

static void release_all_controller_handles() {
    aero::gyro::shutdown();
    std::lock_guard lock(g_removed_controller_mutex);
    for (SDL_GameController* controller : g_removed_controllers)
        close_controller_handle_locked(controller);
    g_removed_controllers.clear();

    std::vector<SDL_GameController*> controllers;
    recompinput::collect_all_controller_states(controllers);
    for (SDL_GameController* controller : controllers)
        close_controller_handle_locked(controller);
}

static void close_detached_rumble_controller() {
    std::lock_guard lock(g_removed_controller_mutex);
    std::vector<SDL_GameController*> detached;
    recompinput::collect_detached_controller_states(detached);
    for (SDL_GameController* controller : detached) {
        g_removed_controllers.erase(
            std::remove(g_removed_controllers.begin(), g_removed_controllers.end(), controller),
            g_removed_controllers.end());
        close_controller_handle_locked(controller);
    }
    for (auto* controller : g_pads) {
        if (controller == nullptr || SDL_GameControllerGetAttached(controller)) continue;
        g_removed_controllers.erase(
            std::remove(g_removed_controllers.begin(), g_removed_controllers.end(), controller),
            g_removed_controllers.end());
        close_controller_handle_locked(controller);
    }
}

static void refresh_rumble_controller() {
    std::array<SDL_GameController*, 2> assigned{};
    if (recompinput::players::uses_single_player_input()) {
        for (int i = 0; i < SDL_NumJoysticks(); ++i) {
            auto* pad = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
            if (pad != nullptr && SDL_GameControllerGetAttached(pad)) {
                assigned[0] = pad;
                break;
            }
        }
    } else {
        for (int player = 0; player < 2; ++player) {
            auto* pad = recompinput::players::get_player(player).controller;
            if (pad != nullptr && SDL_GameControllerGetAttached(pad)) assigned[player] = pad;
        }
    }
    for (int player = 0; player < 2; ++player) {
        if (g_pads[player] != assigned[player]) {
            if (g_pads[player] != nullptr && SDL_GameControllerGetAttached(g_pads[player]))
                SDL_GameControllerRumble(g_pads[player], 0, 0, 0);
            aero::haptics::stop_player(player);
            g_pads[player] = assigned[player];
        }
    }
}

static void input_poll_stub() {}
static bool input_get_input(int controller_num, uint16_t* buttons, float* x, float* y) {
    if (controller_num < 0 || controller_num >= 2) return false;
    if (aero::menu::captures_input()) {
        if (buttons) *buttons = 0;
        if (x) *x = 0;
        if (y) *y = 0;
        return true;
    }
    const uint32_t snapshot = g_input_snapshot[controller_num].load(std::memory_order_relaxed);
    const int vi = g_vis.load(std::memory_order_relaxed);
    const uint64_t after = g_after_input_packed.load(std::memory_order_relaxed);
    const int after_vi = (int32_t)(after & 0xFFFFFFFFu);
    const bool use_after = controller_num == 0 && after_vi >= 0 && vi >= after_vi;
    const uint16_t held_buttons = use_after ? (uint16_t)(after >> 32) : controller_num == 0 ? g_held_buttons : 0;
    const int8_t held_sx = use_after ? (int8_t)(after >> 48) : controller_num == 0 ? g_held_sx : 0;
    const int8_t held_sy = use_after ? (int8_t)(after >> 56) : controller_num == 0 ? g_held_sy : 0;
    uint16_t b = aero_input_snapshot_buttons(snapshot) | held_buttons;
    if (controller_num == 0 && aero_input_pulse_active(vi, g_pulse_period, g_pulse_duty, g_pulse_start,
                                g_pulse_count))
        b |= g_pulse_buttons;
    int8_t sx = aero_input_snapshot_stick_x(snapshot);
    int8_t sy = aero_input_snapshot_stick_y(snapshot);
    if (sx == 0) sx = held_sx;
    if (sy == 0) sy = held_sy;
    AeroInputScriptEvent script_event{};
    if (controller_num >= 0 && controller_num < 4 &&
        aero_input_script_state(vi, controller_num, g_input_script.data(), g_input_script.size(), &script_event)) {
        b = script_event.buttons;
        sx = script_event.stick_x;
        sy = script_event.stick_y;
    }
    if (controller_num == 0) aero::replay_runtime::input_frame_callback(b, sx, sy);
    if (buttons) *buttons = b;
    if (x) *x = aero_n64_stick_to_normalized(sx);
    if (y) *y = aero_n64_stick_to_normalized(sy);
    return true;
}
static ultramodern::input::connected_device_info_t input_device_info(int controller_num) {
    using namespace ultramodern::input;
    if (controller_num >= 0 && controller_num < 2)
        return { Device::Controller, Pak::RumblePak };
    return { Device::None, Pak::None };
}

static int application_main(int argc, char** argv) {
#if defined(__ANDROID__)
    if (!aero::android::initialize()) return 2;
#endif
#if defined(_WIN32)
    SDL_SetMainReady();
#endif
    const auto cli = aero::cli::parse(argc, argv);
    if (!cli.error.empty()) {
        std::fprintf(stderr, "[error] [cli] %s\n", cli.error.c_str());
        return 2;
    }

    std::optional<std::filesystem::path> executable_dir;
#if !defined(__ANDROID__)
    if (char* base_path = SDL_GetBasePath(); base_path != nullptr) {
        if (const auto parsed = aero::paths::from_utf8(base_path)) executable_dir = *parsed;
        SDL_free(base_path);
    }
#endif

    std::optional<std::filesystem::path> rom_path;
    if (cli.rom_path) {
        rom_path = aero::paths::from_utf8(*cli.rom_path);
        if (!rom_path) {
            std::fprintf(stderr, "[error] [cli] --rom path cannot be represented on this system\n");
            return 2;
        }
    }

    const auto cli_data_override = aero::cli::data_override(cli, std::getenv("RECOMPLAUNCHER_DATA"));
    const char* data_argument = cli_data_override ? cli_data_override->path.c_str() : nullptr;
    const char* data_source = cli_data_override && cli_data_override->source == aero::cli::DataSource::CommandLine
        ? "--data"
        : "RECOMPLAUNCHER_DATA";
    std::optional<std::filesystem::path> data_override;
    if (data_argument != nullptr) {
        auto parsed = aero::paths::from_utf8(data_argument);
        if (!parsed) {
            std::fprintf(stderr, "[error] [cli] %s path cannot be represented on this system\n", data_source);
            return 2;
        }
        std::error_code absolute_error;
        auto absolute = std::filesystem::absolute(*parsed, absolute_error);
        if (absolute_error) {
            std::fprintf(stderr, "[error] [cli] %s directory cannot be resolved: %s\n",
                         data_source, absolute_error.message().c_str());
            return 2;
        }
        parsed = std::move(absolute);
        std::error_code create_error;
        std::filesystem::create_directories(*parsed, create_error);
        if (create_error) {
            std::fprintf(stderr, "[error] [cli] %s directory cannot be created: %s\n",
                         data_source, create_error.message().c_str());
            return 2;
        }
        data_override = std::move(*parsed);
    }
    aero::paths::configure_data_root(data_override, executable_dir);

    if (!aero_log_parse_args(argc, argv)) {
        (void)aero_log_initialize();
        std::fprintf(stderr, "[error] [log] %s\n", aero_log_last_error());
        return 2;
    }
    (void)aero_log_initialize();
    if (std::getenv("AERO_LIGHTING_SELFTEST")) {
        return headless::run_lighting_selftest();
    }

    if (const char* ct = std::getenv("AERO_CRASH_TEST")) {
        AERO_LOG_INFO("probe", "AERO_CRASH_TEST=%s; injecting deliberate crash in 2s\n", ct);
        std::thread([](const char* reason){
            std::this_thread::sleep_for(std::chrono::seconds(2));
            aero::crash::record_recent(0x80001CD0u, 0x800024F8u);
            aero::crash::record_recent(AERO_ENTRY(aero_init_audio), 0);
            aero::crash::crash_dump_and_die(reason);
        }, ct).detach();
    }

    aero::config::load_and_apply_graphics();

    std::filesystem::path config_dir = aero::config::app_config_dir();
    std::filesystem::create_directories(config_dir);
    recomp::register_config_path(config_dir);

    const char* rumble = std::getenv("AERO_RUMBLE");
    const char* turbo_rumble = std::getenv("AERO_RUMBLE_TURBO");
    aero::haptics::configure(!rumble || std::strcmp(rumble, "0") != 0,
                           !turbo_rumble || std::strcmp(turbo_rumble, "0") != 0);

    recomp::GameEntry game{};
    game.rom_hash          = 0x89ea0690f3e22201ULL;
    game.internal_name     = "AEROGAUGE           ";
    game.display_name      = "AeroGauge";
    game.game_id           = u8"aerogauge.us";
    game.mod_game_id       = aero::mods::game_id;
    game.is_enabled        = true;
    game.save_type         = recomp::SaveType::Eep4k;
    game.entrypoint_address = AERO_GUEST_ENTRY(aero_start_program);
    game.entrypoint        = aero_start_program;
    game.on_init_callback  = on_init_cb;
    game.thread_create_callback = thread_create_cb;
    recomp::register_game(game);
    aero::mods::register_content();
    aero::session_input::initialize();
    if (!aero::replay_runtime::initialize_from_environment()) {
        const std::string terminal = aero::replay_runtime::terminal_reason();
        const char* reason = terminal.empty() ? "invalid_configuration" : terminal.c_str();
        AERO_LOG_ERROR("replay", "cannot initialize input record/replay: %s\n", reason);
        write_harness_result(reason, 2);
        aero_log_shutdown();
        return 2;
    }
#ifdef AERO_JAPAN_SUPPORT
    auto japan_game = game;
    japan_game.rom_hash = 0xd10125abf640077fULL;
    japan_game.game_id = u8"aerogauge.jp.rev_a";
    japan_game.mod_game_id = aero::mods::japan_game_id;
    japan_game.display_name = "AeroGauge (Japan, Rev A)";
    recomp::register_game(japan_game);
#endif

#if !defined(__ANDROID__) && !defined(__PROSPERO__)
    const bool interactive_rom_setup = aero_rt64::enabled();
#else
    constexpr bool interactive_rom_setup = false;
#endif
    const auto selected_rom = aero::rom::select_startup_rom(
        rom_path,
        game,
#ifdef AERO_JAPAN_SUPPORT
        &japan_game,
#else
        nullptr,
#endif
        interactive_rom_setup,
        executable_dir
    );
    if (!selected_rom.region) {
#if defined(__PROSPERO__)
        if (!selected_rom.cancelled) {
            ps5_notify("The game could not find a ROM. Copy an unmodified USA or Japan Rev A dump (.z64, .n64, or .v64) into the game's folder.");
        }
#endif
        aero_log_shutdown();
        return selected_rom.cancelled ? 0 : 1;
    }
    std::u8string game_id = game.game_id;
#ifdef AERO_JAPAN_SUPPORT
    aero_japan = *selected_rom.region == aero::rom::Region::JapanRevA;
    if (aero_japan) game_id = japan_game.game_id;
#endif
    AERO_LOG_INFO("probe", "ROM validated; rom_hash matches (%s)\n",
                 AERO_BRANCH("USA", "Japan Rev A"));
#ifdef AERO_JAPAN_SUPPORT
    if (aero_japan) register_overlays_jp();
    else
#endif
        register_overlays();
    aero::crash::install();
    auto pak_path = config_dir / "saves" / AERO_BRANCH("aerogauge.us.mpk", "aerogauge.jp.rev_a.mpk");
    if (const char* path = std::getenv("AERO_PAK_PATH"); path && *path)
        pak_path = std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(path)));
    if (!pak_path.parent_path().empty()) std::filesystem::create_directories(pak_path.parent_path());
    const char* pak_enabled = std::getenv("AERO_CONTROLLER_PAK");
    aero::pak::configure(pak_path, !pak_enabled || std::strcmp(pak_enabled, "0") != 0);

    std::thread starter([game_id]() {
        aero::startup::Mode mode;
        {
            std::unique_lock lock(g_startup_mode_mutex);
            g_startup_mode_changed.wait(lock, [] {
                return g_startup_mode.has_value();
            });
            mode = *g_startup_mode;
        }
        if (mode == aero::startup::Mode::Launcher) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        AERO_LOG_INFO("probe", "calling start_game\n");
        std::u8string gid = game_id;
        recomp::start_game(gid, "");
    });
    starter.detach();

    const int wd_sec = watchdog_seconds();
    std::thread watchdog([wd_sec]() {
        std::this_thread::sleep_for(std::chrono::seconds(wd_sec));
        AERO_LOG_INFO("probe", "WATCHDOG %ds: threads=%d vis=%d first_vi=%d\n",
                     wd_sec, g_threads.load(), g_vis.load(), (int)g_first_vi.load());
        boot_summary_and_exit();
    });
    watchdog.detach();

    recomp::Configuration cfg{};
    cfg.project_version = recomp::Version{1, 0, 0, std::string{}};
    cfg.rsp_callbacks.get_rsp_microcode = get_rsp_microcode_stub;
    cfg.renderer_callbacks.create_render_context = headless::create_render_context;
    cfg.gfx_callbacks.create_window = create_window_stub;
    cfg.gfx_callbacks.update_gfx = update_gfx_stub;
    cfg.main_thread_input_deadline = AeroInputCadence::period;
    cfg.events_callbacks.vi_callback = vi_cb;
    cfg.error_handling_callbacks.message_box = message_box_stub;

    if (const char* in = std::getenv("AERO_MODERN_INPUT")) {
        char* end = nullptr;
        g_held_buttons = (uint16_t)std::strtoul(in, &end, 16);
        if (end != nullptr && *end == ':') {
            g_held_sx = (int8_t)std::strtol(end + 1, &end, 10);
            if (end != nullptr && *end == ':') {
                g_held_sy = (int8_t)std::strtol(end + 1, nullptr, 10);
            }
        }
    }
    if (const char* in = std::getenv("AERO_MODERN_INPUT_AFTER")) {
        int start_vi = -1, sx = 0, sy = 0;
        unsigned buttons = 0;
        char trailing = '\0';
        if (std::sscanf(in, "%d:%x:%d:%d%c", &start_vi, &buttons, &sx, &sy,
                        &trailing) == 4 && start_vi >= 0 && buttons <= 0xFFFFu &&
            sx >= -127 && sx <= 127 && sy >= -127 && sy <= 127) {
            const uint64_t packed = (uint32_t)start_vi |
                                    ((uint64_t)(uint16_t)buttons << 32) |
                                    ((uint64_t)(uint8_t)sx << 48) |
                                    ((uint64_t)(uint8_t)sy << 56);
            g_after_input_packed.store(packed, std::memory_order_release);
            AERO_LOG_DEBUG("probe", "input after: vi=%d buttons=%04x stick=%d,%d\n",
                         start_vi, buttons, sx, sy);
        } else {
            AERO_LOG_WARN("probe", "ignoring malformed AERO_MODERN_INPUT_AFTER=%s\n", in);
        }
    }
    if (const char* pu = std::getenv("AERO_INPUT_PULSE")) {
        char* end = nullptr;
        g_pulse_buttons = (uint16_t)std::strtoul(pu, &end, 16);
        if (end && *end == ':') g_pulse_period = (int)std::strtol(end + 1, &end, 10);
        if (end && *end == ':') g_pulse_duty   = (int)std::strtol(end + 1, &end, 10);
        if (end && *end == ':') g_pulse_start  = (int)std::strtol(end + 1, &end, 10);
        if (end && *end == ':') g_pulse_count  = (int)std::strtol(end + 1, nullptr, 10);
        AERO_LOG_DEBUG("probe", "input pulse: btn=%04x period=%d duty=%d start=%d count=%d\n",
                     g_pulse_buttons, g_pulse_period, g_pulse_duty, g_pulse_start, g_pulse_count);
    }
    if (const char* script = std::getenv("AERO_INPUT_SCRIPT")) {
        g_input_script.clear();
        bool valid = true;
        std::string text(script);
        size_t begin = 0;
        while (begin <= text.size()) {
            const size_t comma = text.find(',', begin);
            const size_t end = comma == std::string::npos ? text.size() : comma;
            const std::string token = text.substr(begin, end - begin);
            AeroInputScriptEvent event{};
            if (!aero_input_parse_script_event(token.c_str(), &event)) {
                valid = false;
                break;
            }
            g_input_script.push_back(event);
            if (comma == std::string::npos) break;
            begin = comma + 1;
        }
        if (!valid || g_input_script.empty() || g_input_script.size() > 128) {
            AERO_LOG_WARN("probe", "ignoring malformed AERO_INPUT_SCRIPT=%s\n", script);
            g_input_script.clear();
        } else {
            std::stable_sort(g_input_script.begin(), g_input_script.end(),
                             [](const AeroInputScriptEvent& a, const AeroInputScriptEvent& b) {
                                 return a.vi < b.vi;
                             });
            AERO_LOG_DEBUG("probe", "input script: %zu events, vi %d..%d\n",
                           g_input_script.size(), g_input_script.front().vi, g_input_script.back().vi);
        }
    }
    cfg.input_callbacks.poll_input = input_poll_stub;
    cfg.input_callbacks.get_input = input_get_input;
    cfg.input_callbacks.set_rumble = [](int channel, bool on) {
        aero::haptics::motor(on, channel);
    };
    cfg.input_callbacks.get_connected_device_info = input_device_info;
    AERO_LOG_INFO("probe", "input: controller0 connected (default), buttons=%04x\n", g_held_buttons);

    aero::audio::init(48000);
    aero::audio::get_callbacks(&cfg.audio_callbacks);
    aero::music::select_pack(aero::config::music_pack());
    aero::music::start();
    AERO_LOG_INFO("probe", "audio: callbacks wired (queue_samples/get_frames_remaining/set_frequency)\n");

    if (const char* e = std::getenv("AERO_QUIT_AFTER_MS")) {
        const long value = std::strtol(e, nullptr, 10);
        if (value > 0) {
            std::thread([value]() {
                std::this_thread::sleep_for(std::chrono::milliseconds{value});
                AERO_LOG_INFO("probe", "AERO_QUIT_AFTER_MS=%ld; requesting the coordinated quit\n",
                             value);
                request_quit();
            }).detach();
        }
    }

#if !defined(__PROSPERO__)
    aero::texture_pack::apply_pending(recomp::mods::get_mods_directory());
#endif

    AERO_LOG_INFO("probe", "calling recomp::start\n");
    recomp::start(cfg);

    aero::menu::shutdown();

    aero::music::shutdown();
    aero::audio::shutdown();
    if (g_port_window != nullptr) {
        SDL_DestroyWindow(g_port_window);
        g_port_window = nullptr;
    }
    print_boot_summary();
    const auto outcome = write_harness_result("runtime_return", g_first_vi.load() ? 0 : 2);
    aero_log_shutdown();
    return outcome.exit_code;
}

#if defined(_WIN32)
static int windows_command_line_main() {
    int argument_count = 0;
    wchar_t** wide_arguments = CommandLineToArgvW(GetCommandLineW(), &argument_count);
    if (wide_arguments == nullptr) return 2;
    std::vector<std::string> argument_strings;
    std::vector<char*> argument_pointers;
    argument_strings.reserve(static_cast<size_t>(argument_count));
    argument_pointers.reserve(static_cast<size_t>(argument_count) + 1);
    for (int i = 0; i < argument_count; ++i) {
        const int size = WideCharToMultiByte(CP_UTF8, 0, wide_arguments[i], -1, nullptr, 0,
                                             nullptr, nullptr);
        std::string utf8(size > 0 ? static_cast<size_t>(size - 1) : 0, '\0');
        if (size > 0) {
            WideCharToMultiByte(CP_UTF8, 0, wide_arguments[i], -1, utf8.data(), size, nullptr,
                                nullptr);
        }
        argument_strings.push_back(std::move(utf8));
    }
    LocalFree(wide_arguments);
    for (std::string& argument : argument_strings)
        argument_pointers.push_back(argument.data());
    argument_pointers.push_back(nullptr);
    return application_main(argument_count, argument_pointers.data());
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return windows_command_line_main();
}
#else
int main(int argc, char** argv) {
#if defined(__PROSPERO__)
    ps5_game_start();
    char program[] = "/app0/eboot.bin", option[] = "--data", folder[] = PS5_DATA_FOLDER;
    char* arguments[] = {program, option, folder, nullptr};
    argc = 3;
    argv = arguments;
#endif
    return application_main(argc, argv);
}
#endif

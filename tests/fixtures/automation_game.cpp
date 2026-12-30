#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "aero_harness_report.h"
#include "aero_input.h"
#include "aero_replay_runtime.h"

#define AERO_LOG_INFO(tag, ...) std::fprintf(stderr, __VA_ARGS__)

static std::atomic<int> g_threads{4}, g_vis{0}, g_max_state{5}, g_swaps{0}, g_loaded_track{2};
static std::atomic<bool> g_first_vi{false};
static const int kQuitAfterVis = std::atoi(std::getenv("AERO_MODERN_MAX_VIS"));
static std::atomic<uint32_t> g_input_snapshot[2]{};
static std::atomic<uint64_t> g_after_input_packed{UINT64_MAX};
static uint16_t g_held_buttons = 0, g_pulse_buttons = 0;
static int8_t g_held_sx = 0, g_held_sy = 0;
static int g_pulse_period = 0, g_pulse_duty = 0, g_pulse_start = 0, g_pulse_count = 0;
static std::vector<AeroInputScriptEvent> g_input_script;
static int g_eeprom_flushes = 0, g_config_flushes = 0;

namespace aero::session_input { void run_script(int) {} }
namespace aero::menu { bool captures_input() { return false; } }
namespace aero::config { void flush_config_writes() { ++g_config_flushes; } }
extern "C" void aero_flush_eeprom() { ++g_eeprom_flushes; }
void aero_log_flush() {
    std::fprintf(stderr, "flushes eeprom=%d config=%d\n", g_eeprom_flushes, g_config_flushes);
}
int aero_warp_applied() { return 1; }
int aero_warp_failed() { return 0; }
int aero_warp_track() { return 2; }
int aero_warp_craft() { return 3; }
void vi_pace_probe() {}
void state_probe() {}
void menu_probe() {}
void warp_at_probe(int) {}
void pace_probe(int) {}
void render_health_probe() {}
void lambo_thread_trace_dump(int) {}

@PRODUCTION_WIRING@

int main() {
    if (!aero::replay_runtime::initialize_from_environment()) {
        write_harness_result(aero::replay_runtime::terminal_reason().c_str(), 2);
        return 2;
    }
    g_input_snapshot[0] = aero_input_pack(0x0008, 80, -80);
    g_input_snapshot[1] = aero_input_pack(0x0004, 11, -11);
    for (;;) {
        uint16_t buttons[2]{};
        float x[2]{}, y[2]{};
        for (int port = 0; port < 2; ++port) input_get_input(port, &buttons[port], &x[port], &y[port]);
        std::fprintf(stderr, "input p1=%04x:%d:%d p2=%04x\n", buttons[0],
                     (x[0] > 0) - (x[0] < 0), (y[0] > 0) - (y[0] < 0), buttons[1]);
        ++g_swaps;
        vi_cb();
    }
}

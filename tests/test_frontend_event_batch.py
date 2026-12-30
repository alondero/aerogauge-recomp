"""Execute the frontend batch dispatcher without pumping SDL under the UI lock."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.patched_source import ROOT, method, patched_file


@unittest.skipUnless(shutil.which("g++"), "g++ needed for event dispatch fixture")
@unittest.skipUnless((ROOT / "lib/RecompFrontend/.git").exists(), "frontend not initialized")
class EventBatchTests(unittest.TestCase):
    def test_batch_dispatch_preserves_order_and_finishes_binding_and_startup(self):
        with tempfile.TemporaryDirectory(prefix="aero-events-") as temporary:
            tree = Path(temporary)
            source = patched_file(ROOT / "lib/RecompFrontend", "recompinput/src/input_events.cpp", tree)
            dispatch = method(source, "void handle_events(std::span<const SDL_Event>")
            fixture = r'''
#include <span>
#include <vector>
#include <cassert>
struct SDL_Event { int type; };
constexpr int SDL_ENABLE = 1, SDL_DISABLE = 0;
constexpr bool SDL_TRUE = true, SDL_FALSE = false;
static int starts = 0, bindings = 0, cursors = 0;
static bool started = false, locked = false;
static std::vector<int> seen;
void SDL_ShowCursor(int) { assert(locked); ++cursors; }
void SDL_SetRelativeMouseMode(bool) { assert(locked); }
namespace ultramodern { bool is_game_started() { return started; } }
namespace recompui {
namespace config::general {
bool has_mouse_sensitivity_option() { return true; }
int get_mouse_sensitivity() { return 0; }
}
bool get_cursor_visible() { return true; }
void process_game_started() { assert(locked); ++starts; }
}
namespace recompinput {
bool game_input_disabled() { return false; }
namespace binding { void stop_skipping_events() { assert(locked); ++bindings; } }
bool sdl_event_filter(void*, SDL_Event* event) {
    assert(locked); seen.push_back(event->type); return event->type == 3;
}
// DISPATCH
}
int main() {
    locked = true;
    recompinput::handle_events({});
    assert(bindings == 1 && starts == 0);
    started = true;
    const std::vector<SDL_Event> batch{{1}, {2}};
    recompinput::handle_events(batch);
    recompinput::handle_events({});
    assert(seen == std::vector<int>({1, 2}) && starts == 1 && bindings == 3);
    assert(batch[0].type == 1 && batch[1].type == 2 && cursors == 2);
    const std::vector<SDL_Event> quit{{3}, {4}};
    recompinput::handle_events(quit);
    assert(seen == std::vector<int>({1, 2, 3}) && starts == 1 && bindings == 4);
}
'''
            cpp = tree / "fixture.cpp"
            cpp.write_text(fixture.replace("// DISPATCH", dispatch), encoding="utf-8")
            exe = tree / "fixture.exe"
            result = subprocess.run(["g++", "-std=c++20", str(cpp), "-o", str(exe)],
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            subprocess.run([str(exe)], check=True, timeout=10)

    def test_host_pumps_sdl_outside_the_lock_and_applies_a_frame_under_it(self):
        source = (ROOT / "src/main.cpp").read_text(encoding="utf-8")
        fixture = r'''
#include <atomic>
#include <cassert>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>
#include "aero_input_cadence.h"
#define AERO_LOG_INFO(tag, ...) std::printf(__VA_ARGS__)
struct SDL_Event { int type; };
static std::deque<int> pending{1, 2, 3};
static std::vector<int> dispatched;
static std::string frame;
static bool locked = false;
static std::atomic<bool> g_quit_requested, g_menu_toggle_requested, g_fullscreen_requested, g_window_close_requested;
static void step(char name) { assert(locked); frame += name; }
int SDL_PollEvent(SDL_Event* event) {
    assert(!locked);
    if (pending.empty()) return 0;
    event->type = pending.front();
    pending.pop_front();
    return 1;
}
namespace aero_rt64 { bool enabled() { return true; } }
namespace aero::menu {
void update() {}
bool captures_input() { return false; }
void toggle() { step('m'); }
void toggle_fullscreen() { step('f'); }
template<typename Update> void run_input_update(Update update) { locked = true; update(); locked = false; }
}
namespace aero::session_input { void sample(bool) {} }
namespace aero::gyro { void update() { step('g'); } }
namespace recompinput {
void handle_events(const std::vector<SDL_Event>& events) {
    step('e');
    for (const auto& event : events) dispatched.push_back(event.type);
    g_menu_toggle_requested = !events.empty();
}
void poll_inputs() { step('p'); }
namespace players { void restore_controllers() { assert(locked); } }
}
static int shutdowns = 0, quits = 0;
static void coordinated_shutdown() { assert(!locked); ++shutdowns; }
static void request_quit() { ++quits; }
static void release_all_controller_handles() { assert(locked); }
static void release_removed_controllers() { assert(locked); }
static void close_detached_rumble_controller() { assert(locked); }
static void refresh_menu_toggle_bindings() { assert(locked); }
static void sample_input() { step('s'); }
static void developer_input_tick() { assert(locked); }
static void refresh_rumble_controller() { assert(locked); }
static void rumble_apply() { assert(locked); }
// PUMP
static void run_until_frame() {
    frame.clear();
    while (frame.empty()) update_gfx_stub(nullptr);
}
int main() {
    run_until_frame();
    assert(dispatched == std::vector<int>({1, 2, 3}));
    assert(frame == "empgs");
    run_until_frame();
    assert(dispatched.size() == 3 && frame == "epgs");
    g_window_close_requested = true;
    run_until_frame();
    assert(quits == 1);
    pending = {4};
    g_quit_requested = true;
    update_gfx_stub(nullptr);
    assert(shutdowns == 1 && pending.size() == 1);
}
'''
        with tempfile.TemporaryDirectory(prefix="aero-pump-") as temporary:
            cpp = Path(temporary) / "fixture.cpp"
            cpp.write_text(fixture.replace("// PUMP", method(source, "static void update_gfx_stub(")), encoding="utf-8")
            exe = cpp.with_suffix(".exe")
            built = subprocess.run(["g++", "-std=c++20", "-I", str(ROOT / "src"), str(cpp), "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(built.returncode, 0, built.stderr)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()

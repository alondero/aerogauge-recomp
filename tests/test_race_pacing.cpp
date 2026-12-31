#include "aero_race_pacing.h"

#include <cstdio>
#include <cstdlib>

using namespace aero::race_pacing;

static void require(bool condition, const char* message) {
    if (condition) return;
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
}

struct Session {
    Monitor monitor;
    uint32_t framebuffer = 1;

    bool frame(int refreshes, Stage stage = Stage::Racing) {
        bool reported = false;
        for (int i = 1; i < refreshes; ++i) reported |= monitor.refresh(stage, framebuffer).has_value();
        return monitor.refresh(stage, ++framebuffer).has_value() || reported;
    }
};

int main() {
    Session session;
    require(!session.frame(2, Stage::Ended), "no report without a race");
    session.monitor.add_display_list({.total_ms = 90.0});
    for (int refreshes : {2, 2, 2, 3, 1, 2}) require(!session.frame(refreshes), "no report during a race");
    session.monitor.add_display_list({.total_ms = 5.0});
    session.monitor.add_display_list({.total_ms = 20.0, .gpu_ms = 11.0, .textures_ms = 4.0, .queue_ms = 1.0});
    session.monitor.add_display_list({.total_ms = 18.0});
    require(!session.frame(30, Stage::Paused), "a pause does not end the race");
    session.frame(30);
    session.frame(2);

    const auto report = session.monitor.refresh(Stage::Ended, session.framebuffer);
    require(report.has_value(), "the end of a race reports");
    require(report->frames == 6, "frames are counted without the pause");
    require(report->late == 1 && report->longest_frame == 3, "only the three-refresh frame is late");
    require(report->slow_display_lists == 2 && report->slowest[0].total_ms == 20.0 &&
                report->slowest[1].total_ms == 18.0 && report->slowest[2].total_ms == 5.0,
            "display lists count during the race only");
    require(format(*report, 144) == "race: 6 game frames, 1 late (16.7%), longest 50 ms"
                                    " | display lists over one refresh: 2, longest 20.0 ms | display 144 Hz",
            "report text");
    require(format(report->slowest[0]) == "slow display list at 0.2 s: 20.0 ms"
                                          " | waited for GPU 11.0, textures 4.0, render queue 1.0 | other 4.0",
            "display list text");
    require(format(*report, 0).ends_with("display rate unknown"), "unknown display rate");
    require(!session.frame(2, Stage::Ended), "a race reports once");

    session.frame(2);
    session.frame(2);
    require(session.monitor.finish()->frames == 1 && !session.monitor.finish(), "quitting reports an unfinished race");
    std::puts("race_pacing: ok");
}

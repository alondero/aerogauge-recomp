#include "aero_render_health.h"

#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>

using namespace aero::render_health;
using std::chrono::milliseconds;
using std::chrono::seconds;

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

struct Session {
    Monitor monitor;
    Clock::time_point now{seconds(100)};
    int frames = 0;

    std::optional<Report> run(int frame_count, milliseconds frame_time, milliseconds busy) {
        std::optional<Report> last;
        for (int i = 0; i < frame_count; ++i) {
            monitor.begin(Step::DisplayList, now);
            monitor.end(now + busy);
            now += frame_time;
            ++frames;
            if (auto report = monitor.tick(frames, now)) last = report;
        }
        return last;
    }
};

static Stall stall_for(Timings timings) {
    Session session;
    session.monitor.set_timings(timings);
    const auto report = session.run(30, milliseconds(600), milliseconds(580));
    require(report && !report->recovered, "a 1.7 fps session is reported");
    return report->stall;
}

int main() {
    {
        Session session;
        require(!session.run(900, milliseconds(33), milliseconds(5)), "30 fps is not reported");
    }
    {
        Monitor monitor;
        for (int second = 0; second < 60; ++second)
            require(!monitor.tick(0, Clock::time_point(seconds(100 + second))), "a renderer that never ran is not reported");
    }
    require(stall_for({2, 5, 3}) == Stall::Presentation, "fast rendering with long frames points at presentation");
    require(stall_for({2, 590, 570}) == Stall::Gpu, "long GPU work points at the GPU");
    require(stall_for({2, 590, 5}) == Stall::RenderThread, "long rendering without GPU work points at the render thread");
    require(stall_for({570, 5, 3}) == Stall::DisplayListCpu, "long display list work points at the CPU");
    {
        Session session;
        const auto report = session.run(30, milliseconds(600), milliseconds(5));
        require(report && report->stall == Stall::OutsideRenderer, "an idle graphics thread points outside the renderer");
    }
    {
        Session session;
        session.monitor.begin(Step::DisplayList, session.now);
        std::optional<Report> report;
        for (int vi = 0; vi < 660 && !report; ++vi) {
            session.now += milliseconds(16);
            report = session.monitor.tick(1, session.now);
        }
        require(report && report->frames == 0 && report->stall == Stall::NoFrames, "a blocked graphics thread is reported");
        require(report->step == Step::DisplayList && report->display_list_share > 0.99, "the unfinished step is counted");
    }
    {
        Session session;
        require(session.run(20, milliseconds(600), milliseconds(5)).has_value(), "the first slow window warns");
        require(!session.run(60, milliseconds(600), milliseconds(5)), "warnings do not repeat within a minute");
        require(session.run(60, milliseconds(600), milliseconds(5)).has_value(), "a lasting slowdown warns again");
        const auto report = session.run(900, milliseconds(33), milliseconds(5));
        require(report && report->recovered, "recovery is reported once");
        require(!session.run(900, milliseconds(33), milliseconds(5)), "a healthy session stays quiet after recovery");
    }
    {
        Session session;
        session.run(1, milliseconds(33), milliseconds(5));
        session.now += seconds(120);
        require(!session.monitor.tick(session.frames, session.now), "a suspended session is not reported");
    }
    {
        Session session;
        session.monitor.begin(Step::ScreenUpdate, session.now);
        std::optional<Report> report;
        for (int frame = 1; frame <= 30 && !report; ++frame) {
            session.now += milliseconds(600);
            report = session.monitor.tick(frame, session.now);
        }
        require(report && report->stall == Stall::ScreenUpdate, "long screen updates point at the screen update");
        require(report->screen_update_share > 0.99 && report->display_list_share == 0.0, "screen update time is kept apart");
    }
    {
        Monitor monitor;
        const Clock::time_point start(seconds(100));
        monitor.begin(Step::Idle, start);
        monitor.tick(0, start);
        monitor.begin(Step::DisplayList, start + seconds(5));
        monitor.end(start + seconds(1));
        const auto report = monitor.tick(1, start + seconds(10));
        require(report && report->display_list_share == 0.0, "a late end cannot subtract busy time");
    }
    {
        Monitor monitor;
        const Clock::time_point start(seconds(100));
        monitor.begin(Step::Idle, start);
        monitor.tick(0, start);
        const auto first = monitor.tick(1, start + seconds(10));
        require(first.has_value(), "the first window is reported");
        monitor.begin(Step::DisplayList, start + seconds(2));
        monitor.end(start + seconds(11));
        std::optional<Report> report;
        for (int second = 20; second <= 70; second += 10) {
            const auto next = monitor.tick(second, start + seconds(second));
            if (second == 20) require(!next, "the repeat limit applies");
            if (next) report = next;
        }
        require(report && report->display_list_share == 0.0, "later windows start clean");
    }
    {
        Monitor monitor;
        const Clock::time_point start(seconds(100));
        monitor.begin(Step::Idle, start);
        monitor.tick(0, start + seconds(5));
        monitor.begin(Step::DisplayList, start + seconds(1));
        const auto report = monitor.tick(1, start + seconds(15));
        require(report && report->display_list_share <= 1.0, "a late begin cannot add time from before the window");
    }
    {
        Report report;
        report.frames = 15;
        report.seconds = 10.0;
        report.fps = 1.5;
        report.display_list_share = 0.97;
        report.step = Step::DisplayList;
        report.timings = {2.0, 5.0, 3.0};
        report.stall = Stall::Presentation;
        require(format(report) ==
                    "slow rendering: 15 frames in 10.0 s (1.5 fps); likely stall: presenting frames to the window"
                    " | graphics thread in a display list, display lists 97%, screen updates 0%"
                    " | recent average ms: display list CPU 2.0, render 5.0, GPU 3.0",
                "the warning carries the stall and its evidence");
        report.recovered = true;
        report.fps = 29.9;
        require(format(report) == "rendering recovered: 29.9 fps", "the recovery line carries the frame rate");
    }
    const double broken[3] = {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(), 8.0};
    require(recent_average(broken, 3, 0) == 8.0, "non-finite entries are ignored");
    require(format_driver(0x10DE, 0, true) == "unknown", "a missing driver version is not decoded");
    const double history[4] = {40.0, 10.0, 0.0, 20.0};
    require(recent_average(history, 4, 2, 3) == (10.0 + 40.0 + 20.0) / 3.0, "the newest entries wrap around");
    require(recent_average(history, 4, 3, 1) == 0.0, "empty entries have no average");
    require(format_driver(0x10DE, 0x20000000100440, true) == "32.0.16.1088 (NVIDIA 610.88)", "NVIDIA drivers show their release");
    require(format_driver(0x10DE, 0x00200000000f19be, true) == "32.0.15.6590 (NVIDIA 565.90)", "older NVIDIA releases decode");
    require(format_driver(0x1002, 0x1800142B080004, true) == "24.20.11016.4", "other vendors show the Windows version");
    require(format_driver(0x10DE, 0x99, false) == "0x99", "Vulkan versions stay raw");
    std::puts("PASS render health: slow rendering is timed, attributed and rate limited");
}

#include "aero_perf_overlay.h"

#include <cstdlib>

#include "aero_config.h"
#include "aero_log.h"
#include "aero_perf_view.h"
#include "aero_settings.h"
#include "recompui/recompui.h"
#include "util/file.h"

namespace aero::menu {
namespace {

using namespace recompui;
using perf::Clock;

constexpr auto kTextInterval = std::chrono::milliseconds(250);
constexpr auto kTraceInterval = std::chrono::milliseconds(66);

struct Overlay {
    ContextId context = ContextId::null();
    perf::View view;
    perf::Snapshot snapshot;
    Clock::time_point last_write{};
    bool is_broken = false;
};

Overlay overlay;

bool create_overlay() {
    if (overlay.is_broken) return false;
    hud::register_canvas();
    overlay.context = create_context(file::get_asset_path("hud/perf_overlay.rml"));
    Rml::ElementDocument* document = overlay.context.get_document();
    if (document == nullptr || !overlay.view.attach(document)) {
        AERO_LOG_ERROR("hud", "assets/hud/perf_overlay.rml could not be loaded; the overlay is hidden\n");
        overlay.is_broken = true;
        return false;
    }
    overlay.context.open();
    overlay.context.set_captures_input(false);
    overlay.context.set_captures_mouse(false);
    overlay.context.close();
    return true;
}

void trace_performance() {
    static const bool enabled = std::getenv("AERO_PERF_TRACE") != nullptr;
    static Clock::time_point last_trace{};
    static perf::Snapshot snapshot;
    const auto now = Clock::now();
    if (!enabled || now - last_trace < std::chrono::seconds(1)) return;
    last_trace = now;
    perf::telemetry().read(snapshot, now);
    AERO_LOG_INFO("perf", "present_fps=%.2f vi_hz=%.2f frame_ms=%.3f p99_ms=%.3f render_ms=%.3f gpu_ms=%.3f\n",
                  snapshot.present_fps, snapshot.vi_hz, snapshot.frame_ms.p50, snapshot.frame_ms.p99,
                  snapshot.render_ms, snapshot.gpu_ms);
}

}

bool update_perf_overlay() {
    trace_performance();
    const int mode = aero_setting_int(AERO_SETTING_PERF_OVERLAY);
    if (mode == PERF_OVERLAY_OFF) {
        if (overlay.context != ContextId::null() && is_context_shown(overlay.context)) hide_context(overlay.context);
        return false;
    }
    if (overlay.is_broken || (overlay.context == ContextId::null() && !create_overlay())) return false;
    overlay.view.arrange(mode, aero_setting_int(AERO_SETTING_PERF_OVERLAY_CORNER));
    const auto now = Clock::now();
    if (now - overlay.last_write >= (mode == PERF_OVERLAY_GRAPH ? kTraceInterval : kTextInterval)) {
        overlay.last_write = now;
        perf::telemetry().read(overlay.snapshot, now);
        overlay.view.write(overlay.snapshot);
        if (mode == PERF_OVERLAY_GRAPH) overlay.view.repaint();
    }
    if (!is_context_shown(overlay.context)) show_context(overlay.context, "");
    return true;
}

void step_perf_overlay() {
    const int mode = aero_setting_int(AERO_SETTING_PERF_OVERLAY);
    config::set_setting(AERO_SETTING_PERF_OVERLAY, float((mode + 1) % (PERF_OVERLAY_GRAPH + 1)));
}

void destroy_perf_overlay() { overlay = {}; }

}

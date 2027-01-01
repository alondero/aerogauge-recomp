#include "aero_perf_view.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

#include "aero_settings.h"

namespace aero::perf {
namespace {

using hud::Ink;
using hud::ink;
using hud::Point;

constexpr Ink kPlate = ink(0x050D0F, 0.84f);
constexpr Ink kWell = ink(0x020607, 0.75f);
constexpr Ink kTeal = ink(0x12A39B);
constexpr Ink kSteel = ink(0x16292B);
constexpr Ink kAmber = ink(0xF7A823);
constexpr Ink kCrimson = ink(0xF0222F);
constexpr Ink kBone = ink(0xD8E0D6);
constexpr float kBudgetMs = 1000.0f / 60.0f;
constexpr size_t kBars = 120;
constexpr float kLongestScaleMs = 100.0f;

hud::Canvas* canvas(Rml::ElementDocument* document, const char* selector) {
    return rmlui_dynamic_cast<hud::Canvas*>(document->QuerySelector(selector));
}

Ink bar_ink(float milliseconds, float typical) {
    if (milliseconds > typical * 2.0f) return kCrimson;
    return milliseconds > typical * 1.25f ? kAmber : kTeal;
}

}

bool View::attach(Rml::ElementDocument* document) {
    document_ = document;
    plate_ = canvas(document, ".plate");
    trace_ = canvas(document, ".trace");
    static constexpr const char* kSelectors[Count] = {
        ".fps", "#simulation", "#scale", "#frame", "#render", "#guest",
        "#picture", "#shaders", "#textures", "#audio", "#backend", ".peak"};
    for (int i = 0; i < Count; ++i) {
        labels_[i].element = document->QuerySelector(kSelectors[i]);
        if (labels_[i].element == nullptr) return false;
    }
    if (plate_ == nullptr || trace_ == nullptr) return false;
    plate_->set_paint([this](hud::Painter& painter, Point size) { paint_plate(painter, size); });
    trace_->set_paint([this](hud::Painter& painter, Point size) { paint_trace(painter, size); });
    return true;
}

void View::arrange(int mode, int corner) {
    if (mode == mode_ && corner == corner_) return;
    mode_ = mode;
    corner_ = corner;
    const bool is_right = corner == CORNER_TOP_RIGHT || corner == CORNER_BOTTOM_RIGHT;
    const bool is_bottom = corner == CORNER_BOTTOM_LEFT || corner == CORNER_BOTTOM_RIGHT;
    document_->SetClass("left", !is_right);
    document_->SetClass("right", is_right);
    document_->SetClass("top", !is_bottom);
    document_->SetClass("bottom", is_bottom);
    document_->SetClass("minimal", mode == PERF_OVERLAY_MINIMAL);
    document_->SetClass("detailed", mode == PERF_OVERLAY_DETAILED);
    document_->SetClass("graph", mode == PERF_OVERLAY_GRAPH);
}

void View::set_text(Field field, const char* format, ...) {
    char text[64];
    va_list values;
    va_start(values, format);
    std::vsnprintf(text, sizeof(text), format, values);
    va_end(values);
    Label& label = labels_[field];
    if (label.text == text) return;
    label.text = text;
    label.element->SetInnerRML(label.text);
}

void View::write(const Snapshot& snapshot) {
    shown_ = snapshot;
    const Renderer& renderer = snapshot.renderer;
    set_text(Fps, "%.0f", std::min(snapshot.present_fps, 999.0f));
    set_text(Simulation, "%u HZ", renderer.simulation_hz);
    set_text(Scale, renderer.is_dynamic ? "DRS %.0f%%" : "%.0f%%", renderer.dynamic_scale * 100.0f);
    if (mode_ == PERF_OVERLAY_MINIMAL) return;
    set_text(Frame, "%.1f / %.1f / %.1f MS", snapshot.frame_ms.p50, snapshot.frame_ms.p95, snapshot.frame_ms.p99);
    set_text(Render, "%.1f / %.1f MS", snapshot.render_ms, snapshot.gpu_ms);
    set_text(Guest, "%.0f / %.0f HZ", snapshot.vi_hz, snapshot.swap_hz);
    set_text(Picture, "%uX%u (%.2fX)", renderer.width, renderer.height, renderer.scale);
    set_text(Shaders, renderer.shaders_queued > 0 ? "%u + %u WAIT" : "%u", renderer.shaders_ready,
             renderer.shaders_queued);
    if (renderer.texture_pool_mib > 0) {
        set_text(Textures, "%u / %u MB + %u", renderer.textures_mib, renderer.texture_pool_mib,
                 renderer.textures_queued);
    } else {
        set_text(Textures, "%u WAIT", renderer.textures_queued);
    }
    set_text(Audio, "%u", renderer.audio_rebuffers);
    set_text(Backend, "%s", renderer.backend);
    const float peak = snapshot.frame_count == 0
        ? 0.0f : *std::max_element(snapshot.frames.begin(), snapshot.frames.begin() + ptrdiff_t(snapshot.frame_count));
    set_text(Peak, "PEAK %.0f MS", std::min(peak, 9999.0f));
}

void View::paint_plate(hud::Painter& p, Point size) const {
    const auto outline = {Point{12, 0}, Point{size.x, 0}, Point{size.x, size.y - 16}, Point{size.x - 15, size.y},
                          Point{0, size.y}, Point{0, 14}};
    p.polygon(outline, kPlate);
    p.polygon({{0, 14}, {12, 0}, {size.x, 0}, {size.x, 4}, {14, 4}, {4, 16}, {4, size.y}, {0, size.y}}, kTeal);
    p.slab(11, 8, 66, 14, 6, kTeal);
    p.polygon({{176, 12}, {179, 12}, {171, 68}, {168, 68}}, kSteel);
    p.hazard(size.x - 84, 9, 40, 8, 6, 5, kAmber.faded(0.7f));
    p.bolt({size.x - 11, 13}, 3.5f, kSteel);
    if (size.y > 100) p.slab(14, 74, size.x - 32, 2, 2, kTeal.faded(0.6f));
    p.grime(outline, 0.8f);
}

void View::paint_trace(hud::Painter& p, Point size) const {
    p.rect(0, 0, size.x, size.y, kWell);
    const size_t count = std::min(shown_.frame_count, kBars);
    const float ceiling = std::clamp(shown_.frame_ms.p99 * 1.3f, kBudgetMs * 2.0f, kLongestScaleMs);
    const float width = size.x / float(kBars);
    for (size_t i = 0; i < count; ++i) {
        const float milliseconds = shown_.frames[shown_.frame_count - count + i];
        const float height = std::min(milliseconds / ceiling, 1.0f) * size.y;
        p.rect(size.x - float(count - i) * width, size.y - height, width * 0.72f, height,
               bar_ink(milliseconds, shown_.frame_ms.p50));
    }
    const float budget = size.y - size.y * kBudgetMs / ceiling;
    p.rect(0, budget, size.x, 1.5f, kBone.faded(0.45f));
}

}

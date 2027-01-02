#include <RmlUi/Core.h>

#include <memory>

#include "aero_settings.h"
#include "headless_rml.h"
#include "ui/aero_perf_view.h"

namespace {

using namespace aero::test;

std::unique_ptr<aero::perf::Snapshot> widest_snapshot() {
    auto snapshot = std::make_unique<aero::perf::Snapshot>();
    snapshot->frame_count = aero::perf::kFrames;
    for (size_t i = 0; i < snapshot->frame_count; ++i) snapshot->frames[i] = i == 7 ? 500.0f : 100.0f + float(i % 9);
    snapshot->frame_ms = aero::perf::percentiles(snapshot->frames.data(), snapshot->frame_count);
    snapshot->present_fps = 2400.0f;
    snapshot->vi_hz = 60.0f;
    snapshot->swap_hz = 30.0f;
    snapshot->render_ms = 104.4f;
    snapshot->gpu_ms = 102.2f;
    auto& renderer = snapshot->renderer;
    renderer.width = 7680;
    renderer.height = 2160;
    renderer.scale = 18.0f;
    renderer.dynamic_scale = 0.65f;
    renderer.is_dynamic = true;
    renderer.shaders_queued = 120;
    renderer.shaders_ready = 1400;
    renderer.textures_queued = 250;
    renderer.textures_mib = 4096;
    renderer.texture_pool_mib = 8192;
    renderer.simulation_hz = 120;
    renderer.backend = "VULKAN";
    return snapshot;
}

void gather(Rml::Element* element, std::vector<Box>& texts) {
    if (!element->IsVisible(true)) return;
    if (element->GetNumChildren() == 1 && rmlui_dynamic_cast<Rml::ElementText*>(element->GetFirstChild()))
        texts.push_back(text_box(element));
    for (int i = 0; i < element->GetNumChildren(); ++i) gather(element->GetChild(i), texts);
}

void test_layout(Rml::Context* context, aero::perf::View& view, CountingRender& render, int mode, int corner) {
    const Rml::Vector2i size = context->GetDimensions();
    const std::string where = "mode " + std::to_string(mode) + " corner " + std::to_string(corner);
    view.arrange(mode, corner);
    view.write(*widest_snapshot());
    view.repaint();
    context->Update();
    Rml::Element* panel = context->GetDocument(0)->GetElementById("panel");
    const Rml::Vector2f start = panel->GetAbsoluteOffset(Rml::BoxArea::Border);
    const Rml::Vector2f end = start + panel->GetBox().GetSize(Rml::BoxArea::Border);
    const bool is_right = corner == CORNER_TOP_RIGHT || corner == CORNER_BOTTOM_RIGHT;
    const bool is_bottom = corner == CORNER_BOTTOM_LEFT || corner == CORNER_BOTTOM_RIGHT;
    check(is_right ? start.x > float(size.x) * 0.5f : end.x < float(size.x) * 0.5f, where + ": wrong side");
    check(is_bottom ? start.y > float(size.y) * 0.3f : end.y < float(size.y) * 0.7f, where + ": wrong height");
    std::vector<Box> texts;
    gather(panel, texts);
    check(texts.size() == (mode == PERF_OVERLAY_MINIMAL ? 7u : mode == PERF_OVERLAY_DETAILED ? 23u : 24u),
          where + ": " + std::to_string(texts.size()) + " labels");
    check_boxes(where, texts, size);
    for (const Box& text : texts) {
        check(text.start.x >= start.x && text.end.x <= end.x && text.start.y >= start.y && text.end.y <= end.y,
              where + ": " + text.name + " leaves the panel");
    }
    render.triangles = 0;
    context->Render();
    check(render.triangles > 30 && (mode != PERF_OVERLAY_GRAPH || render.triangles > 250), where + ": not drawn");
}

void test_text(Rml::Context* context, aero::perf::View& view) {
    Rml::ElementDocument* document = context->GetDocument(0);
    const auto snapshot = widest_snapshot();
    snapshot->present_fps = 119.6f;
    view.arrange(PERF_OVERLAY_GRAPH, CORNER_TOP_LEFT);
    view.write(*snapshot);
    check(text_of(document, ".fps") == "120", "the frame rate is rounded");
    check(text_of(document, "#simulation") == "120 HZ", "the simulation rate is shown");
    check(text_of(document, "#scale") == "DRS 65%", "the dynamic resolution is shown");
    check(text_of(document, "#guest") == "60 / 30 HZ", "the game's own rates are shown");
    check(text_of(document, "#picture") == "7680X2160 (18.00X)", "the picture size is shown");
    check(text_of(document, "#shaders") == "1400 + 120 WAIT", "the shader queue is shown");
    check(text_of(document, ".peak") == "PEAK 500 MS", "the longest frame is shown");
    snapshot->renderer.is_dynamic = false;
    snapshot->renderer.dynamic_scale = 1.0f;
    view.write(*snapshot);
    check(text_of(document, "#scale") == "100%", "a fixed resolution is shown");
}

}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string assets = argv[1];
    CountingRender render;
    Rml::SetRenderInterface(&render);
    if (!Rml::Initialise()) return 2;
    for (const char* font : {"/hud/AeroGaugeHud-Regular.ttf", "/hud/AeroGaugeHud-Worn.ttf"})
        check(Rml::LoadFontFace(assets + font), "a display font loads");
    aero::hud::register_canvas();
    Rml::Context* context = Rml::CreateContext("overlay", {1280, 720});
    context->SetDensityIndependentPixelRatio(720.0f / 1080.0f);
    Rml::ElementDocument* document = context->LoadDocument(assets + "/hud/perf_overlay.rml");
    {
        aero::perf::View view;
        check(document != nullptr && view.attach(document), "the overlay loads");
        if (failures == 0) {
            document->Show();
            for (const int mode : {PERF_OVERLAY_MINIMAL, PERF_OVERLAY_DETAILED, PERF_OVERLAY_GRAPH}) {
                for (int corner = CORNER_TOP_LEFT; corner <= CORNER_BOTTOM_RIGHT; ++corner)
                    test_layout(context, view, render, mode, corner);
            }
            test_text(context, view);
            context->ProcessMouseMove(1, 1, 0);
            check(context->GetHoverElement() == nullptr || context->GetHoverElement() == context->GetRootElement(),
                  "the overlay never takes the pointer");
        }
    }
    Rml::Shutdown();
    if (failures == 0) std::puts("perf_overlay_rml: PASS");
    return failures == 0 ? 0 : 1;
}

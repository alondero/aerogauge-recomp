#include <RmlUi/Core.h>

#include <cmath>

#include "aero_settings.h"
#include "headless_rml.h"
#include "ui/aero_hud_view.h"

namespace {

using namespace aero::test;

void gather(Rml::Element* element, std::vector<Box>& panels, std::vector<Box>& texts) {
    if (!element->IsVisible(true)) return;
    for (const char* name : {"timing", "hull", "drive", "split", "warning", "view"}) {
        if (!element->IsClassSet(name)) continue;
        const Rml::Vector2f offset = element->GetAbsoluteOffset(Rml::BoxArea::Border);
        Box box{name, offset, offset + element->GetBox().GetSize(Rml::BoxArea::Border)};
        box.start.x = std::max(box.start.x, 0.0f);
        panels.push_back(box);
    }
    if (element->GetId() == "map") {
        const Rml::Vector2f offset = element->GetAbsoluteOffset(Rml::BoxArea::Border);
        panels.push_back({"map", offset, offset + element->GetBox().GetSize(Rml::BoxArea::Border)});
    }
    if (element->GetNumChildren() == 1 && rmlui_dynamic_cast<Rml::ElementText*>(element->GetFirstChild()))
        texts.push_back(text_box(element));
    for (int i = 0; i < element->GetNumChildren(); ++i) gather(element->GetChild(i), panels, texts);
}

AeroHudMap course() {
    AeroHudMap map{};
    map.serial = 1;
    map.count = 90;
    for (int i = 0; i < map.count; ++i) {
        const float turn = float(i) * 0.0698132f;
        map.points[i] = {std::cos(turn) * 900.0f, std::sin(turn) * 600.0f};
    }
    return map;
}

AeroHudFrame widest_frame(bool is_versus, bool is_ranked) {
    AeroHudFrame frame{};
    frame.is_live = 1;
    frame.race_serial = 1;
    frame.is_versus = is_versus;
    frame.is_ranked = is_ranked;
    frame.laps = 20;
    frame.car_count = is_versus ? 2 : 8;
    frame.course = 1;
    frame.race_microseconds = 4'000'000'000u;
    for (AeroHudPlayer& player : frame.players) {
        player.kilometers_per_hour = 1044.0f;
        player.heat = 90.0f;
        player.damage = 100.0f;
        player.altitude = 88.0f;
        player.rank = 8;
        player.lap = 20;
        player.view = AERO_HUD_VIEW_COCKPIT;
        player.best_lap_microseconds = 3'999'999'000u;
        player.split_delta_milliseconds = -88'880;
    }
    return frame;
}

void settle(aero::hud::View& view, Rml::Context* context, AeroHudFrame frame, const AeroHudMap& map,
            const aero::hud::Options& options) {
    view.update(frame, map, options, 0.016f);
    for (AeroHudPlayer& player : frame.players) {
        player.view = AERO_HUD_VIEW_FAR;
        player.has_split_delta = 1;
        player.split_serial = 1;
    }
    for (int i = 0; i < 4; ++i) {
        view.update(frame, map, options, 0.25f);
        context->Update();
    }
}

void test_layouts(Rml::Context* context, aero::hud::View& view) {
    const Rml::Vector2i sizes[] = {{1200, 900}, {1920, 1080}, {2560, 1080}, {3840, 1080}, {1280, 720}};
    const AeroHudMap map = course();
    for (const Rml::Vector2i size : sizes) {
        context->SetDimensions(size);
        context->SetDensityIndependentPixelRatio(float(size.y) / 1080.0f);
        for (const int style : {HUD_STYLE_MODERN, HUD_STYLE_MINIMAL}) {
            for (const float scale : {0.5f, 1.0f, 1.5f}) {
                for (const int kind : {0, 1, 2}) {
                    const std::string where = std::to_string(size.x) + "x" + std::to_string(size.y) + " style " +
                        std::to_string(style) + " scale " + std::to_string(int(scale * 100)) + " kind " +
                        std::to_string(kind);
                    settle(view, context, widest_frame(kind == 1, kind != 2), map, {style, 0, scale, 1.0f, true});
                    std::vector<Box> panels;
                    std::vector<Box> texts;
                    gather(context->GetDocument(0), panels, texts);
                    check(panels.size() >= (kind == 1 ? 8u : 4u), where + ": panels are missing");
                    check_boxes(where, panels, size);
                    check_boxes(where + " text", texts, size);
                }
            }
        }
    }
}

void test_updates(Rml::Context* context, aero::hud::View& view, CountingRender& render) {
    Rml::ElementDocument* document = context->GetDocument(0);
    context->SetDimensions({1920, 1080});
    context->SetDensityIndependentPixelRatio(1.0f);
    const AeroHudMap map = course();
    aero::hud::Options options{HUD_STYLE_MODERN, HUD_SPEED_KMH, 1.0f, 1.0f, true};
    AeroHudFrame frame = widest_frame(false, true);
    AeroHudPlayer& player = frame.players[0];
    player.kilometers_per_hour = 500.5f;
    player.heat = 10.0f;
    player.rank = 3;
    player.lap = 2;
    frame.laps = 3;
    frame.race_microseconds = 61'250'000;
    for (int i = 0; i < 40; ++i) view.update(frame, map, options, 0.1f);
    context->Update();
    check(text_of(document, ".speed") == "500", "the speed settles on the craft's speed");
    check(text_of(document, ".rank") == "3" && text_of(document, ".field") == "/8", "the place is shown");
    check(text_of(document, ".lap") == "2/3", "the lap is shown");
    check(text_of(document, ".clock") == "01:01.250", "the race clock is shown");
    check(text_of(document, ".turbo") == "TURBO", "Turbo is ready on a cool engine");
    player.heat = 85.0f;
    options.speed_unit = HUD_SPEED_MPH;
    view.update(frame, map, options, 0.1f);
    check(text_of(document, ".turbo") == "HOT", "an overheated engine is called out");
    check(text_of(document, ".speed") == "310" && text_of(document, ".unit") == "MPH", "miles per hour");
    player.boost = 0.5f;
    view.update(frame, map, options, 0.1f);
    check(text_of(document, ".turbo") == "BOOST", "a running Turbo is called out");

    Rml::Element* split = document->QuerySelector(".split");
    player.split_serial = 9;
    player.has_split_delta = 1;
    player.split_delta_milliseconds = 1180;
    view.update(frame, map, options, 0.1f);
    context->Update();
    check(split->IsVisible(true) && text_of(document, ".delta") == "+01.18", "a split appears");
    for (int i = 0; i < 40; ++i) view.update(frame, map, options, 0.1f);
    context->Update();
    check(!split->IsVisible(true), "a split fades away");
    options.shows_splits = false;
    ++player.split_serial;
    view.update(frame, map, options, 0.1f);
    context->Update();
    check(!split->IsVisible(true), "splits can be turned off");

    Rml::Element* warning = document->QuerySelector(".warning");
    check(!warning->IsVisible(true), "no warning while driving forwards");
    player.turn_around = AERO_TURN_LEFT;
    view.update(frame, map, options, 0.1f);
    context->Update();
    check(warning->IsVisible(true), "the wrong way is called out");

    render.triangles = 0;
    context->Render();
    check(render.triangles > 500, "the gauges are drawn as geometry");
    check(render.right <= 1921.0f && render.bottom <= 1081.0f, "nothing is drawn off screen");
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
    Rml::Context* context = Rml::CreateContext("race", {1920, 1080});
    Rml::ElementDocument* document = context->LoadDocument(assets + "/hud/hud_modern.rml");
    {
        aero::hud::View view;
        check(document != nullptr && view.attach(document), "the display loads");
        if (failures == 0) {
            document->Show();
            test_layouts(context, view);
            test_updates(context, view, render);
        }
    }
    Rml::Shutdown();
    if (failures == 0) std::puts("modern_hud_rml: PASS");
    return failures == 0 ? 0 : 1;
}

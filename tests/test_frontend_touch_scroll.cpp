#include <RmlUi/Core.h>
#include <cmath>
#include <cstdio>

#include "core/ui_touch_scroll.h"

namespace {

class NoRender : public Rml::RenderInterface {
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>, Rml::Span<const int>) override { return 0; }
    void RenderGeometry(Rml::CompiledGeometryHandle, Rml::Vector2f, Rml::TextureHandle) override {}
    void ReleaseGeometry(Rml::CompiledGeometryHandle) override {}
    Rml::TextureHandle LoadTexture(Rml::Vector2i&, const Rml::String&) override { return 0; }
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>, Rml::Vector2i) override { return 0; }
    void ReleaseTexture(Rml::TextureHandle) override {}
    void EnableScissorRegion(bool) override {}
    void SetScissorRegion(Rml::Rectanglei) override {}
};

class ManualClock : public Rml::SystemInterface {
public:
    double now = 0.0;
    double GetElapsedTime() override { return now; }
};

class ClickCounter : public Rml::EventListener {
public:
    int clicks = 0;
    void ProcessEvent(Rml::Event&) override { ++clicks; }
};

const char* document_source = R"(
<rml><head><style>
body { width: 800px; height: 600px; margin: 0; padding: 0; }
#list { position: absolute; left: 0; top: 0; width: 400px; height: 300px; overflow-y: auto; }
.row { display: block; width: 380px; height: 100px; }
#handle { position: absolute; left: 500px; top: 0; width: 100px; height: 100px; drag: drag; }
#strip { position: absolute; left: 0; top: 400px; width: 400px; height: 100px; overflow-x: auto; overflow-y: hidden; }
#wide { width: 2000px; height: 100px; }
scrollbarvertical { width: 12px; }
scrollbarvertical slidertrack { height: 100%; }
scrollbarvertical sliderbar { height: 40px; }
scrollbarhorizontal { height: 12px; }
scrollbarhorizontal slidertrack { width: 100%; }
scrollbarhorizontal sliderbar { width: 40px; }
</style></head><body>
<div id="list">
<div class="row" id="row0"/><div class="row" id="row1"/><div class="row" id="row2"/>
<div class="row" id="row3"/><div class="row" id="row4"/><div class="row" id="row5"/>
<div class="row" id="row6"/><div class="row" id="row7"/><div class="row" id="row8"/>
<div class="row" id="row9"/>
</div>
<div id="handle"/>
<div id="strip"><div id="wide"/></div>
</body></rml>)";

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

struct Finger {
    Rml::Context* context;
    recompui::detail::TouchScroll& touch;
    std::uint32_t time = 1000;

    void down(float x, float y) {
        context->ProcessMouseMove(int(x), int(y), 0);
        touch.press(context, {x, y});
        context->ProcessMouseButtonDown(0, 0);
    }
    bool move(float x, float y, std::uint32_t step_ms = 16) {
        time += step_ms;
        bool consumed = touch.move(context, {x, y}, time);
        if (!consumed) context->ProcessMouseMove(int(x), int(y), 0);
        return consumed;
    }
    void up(std::uint32_t wait_ms = 16) {
        time += wait_ms;
        touch.release(context, time);
        context->ProcessMouseButtonUp(0, 0);
        touch.finger_up(context);
    }
};

bool hover_cleared(Rml::Context* context) {
    Rml::Element* hover = context->GetHoverElement();
    return hover == nullptr || hover == context->GetRootElement();
}

}

int main() {
    NoRender render;
    ManualClock clock;
    Rml::SetRenderInterface(&render);
    Rml::SetSystemInterface(&clock);
    if (!Rml::Initialise()) return 1;
    Rml::Context* context = Rml::CreateContext("touch", {800, 600});
    context->SetDensityIndependentPixelRatio(1.0f);
    Rml::ElementDocument* doc = context->LoadDocumentFromMemory(document_source);
    if (!doc) return 1;
    doc->Show();
    context->Update();

    Rml::Element* list = doc->GetElementById("list");
    ClickCounter row_clicks, row1_clicks;
    list->AddEventListener(Rml::EventId::Click, &row_clicks);
    doc->GetElementById("row1")->AddEventListener(Rml::EventId::Click, &row1_clicks);
    check(list->GetScrollHeight() > list->GetClientHeight(), "fixture list overflows");

    recompui::detail::TouchScroll touch;
    Finger finger{context, touch};

    finger.down(100, 150);
    finger.up();
    check(row1_clicks.clicks == 1, "tap clicks the row");
    check(list->GetScrollTop() == 0.0f, "tap does not scroll");
    check(hover_cleared(context), "lifting the finger clears hover");

    finger.down(100, 150);
    check(!finger.move(105, 160), "small jitter reaches RmlUi");
    finger.up();
    check(row1_clicks.clicks == 2, "jittery tap still clicks");
    check(list->GetScrollTop() == 0.0f, "jitter does not scroll");

    finger.down(100, 250);
    check(finger.move(100, 220), "crossing the slop starts a scroll");
    check(touch.is_scrolling(), "gesture is scrolling");
    check(finger.move(100, 170, 200), "scroll motion is consumed");
    check(std::fabs(list->GetScrollTop() - 50.0f) < 0.5f, "list follows the finger");
    finger.up(200);
    check(row_clicks.clicks == 2, "scroll release does not click");
    check(std::fabs(list->GetScrollTop() - 50.0f) < 0.5f, "slow release does not fling");
    check(hover_cleared(context), "scroll leaves no hover");

    finger.down(100, 100);
    finger.move(100, 130);
    finger.move(100, 400, 200);
    finger.up(200);
    check(list->GetScrollTop() == 0.0f, "scroll clamps at the top");

    finger.down(100, 100);
    finger.move(100, 130);
    finger.move(100, 400, 200);
    check(list->GetScrollTop() == 0.0f, "overshoot holds the top");
    finger.move(100, 350, 200);
    check(std::fabs(list->GetScrollTop() - 50.0f) < 0.5f, "reversing after an overshoot scrolls at once");
    finger.up(200);
    list->SetScrollTop(0.0f);

    for (float density : {1.0f, 2.0f}) {
        context->SetDensityIndependentPixelRatio(density);
        context->Update();
        list->SetScrollTop(0.0f);
        finger.down(100, 280);
        finger.move(100, 280 - 25 * density, 20);
        finger.move(100, 272 - 25 * density, 20);
        finger.move(100, 264 - 25 * density, 20);
        finger.move(100, 256 - 25 * density, 20);
        const float released_at = list->GetScrollTop();
        finger.up(10);
        for (int frame = 0; frame < 120; ++frame) {
            clock.now += 1.0 / 60.0;
            context->Update();
        }
        const bool flung = list->GetScrollTop() > released_at + 1.0f;
        check(flung == (density == 1.0f), density == 1.0f ? "0.35 px/ms flings at density 1"
                                                           : "0.35 px/ms does not fling at density 2");
    }
    context->SetDensityIndependentPixelRatio(1.0f);
    context->Update();
    list->SetScrollTop(0.0f);

    finger.down(100, 280);
    finger.move(100, 250, 8);
    finger.move(100, 230, 8);
    finger.move(100, 210, 8);
    const float before_fling = list->GetScrollTop();
    finger.up(8);
    for (int frame = 0; frame < 120; ++frame) {
        clock.now += 1.0 / 60.0;
        context->Update();
    }
    check(list->GetScrollTop() > before_fling + 100.0f, "fast release flings");

    const float top = list->GetScrollTop();
    finger.down(100, 150);
    check(!finger.move(160, 160), "horizontal motion reaches RmlUi");
    finger.up();
    check(list->GetScrollTop() == top, "horizontal motion does not scroll the list");

    finger.down(100, 450);
    check(!finger.move(100, 400), "vertical drag on a horizontal strip reaches RmlUi");
    finger.up();

    finger.down(550, 50);
    check(!finger.move(550, 90), "drag handle keeps vertical motion");
    finger.up();
    check(!touch.is_scrolling(), "drag handle did not become a scroll");

    finger.down(100, 250);
    finger.move(100, 200);
    list->GetParentNode()->RemoveChild(list);
    context->Update();
    check(!finger.move(100, 150), "removed list ends the scroll");
    finger.up();

    Rml::Shutdown();
    Rml::SetRenderInterface(nullptr);
    Rml::SetSystemInterface(nullptr);
    if (!failures) std::puts("Frontend touch scroll: all checks passed");
    return failures ? 1 : 0;
}

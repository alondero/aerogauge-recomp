#include <RmlUi/Core.h>
#include <cmath>
#include <cstdio>

#include "core/ui_touch_events.h"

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

class EventCounter : public Rml::EventListener {
public:
    int count = 0;
    void ProcessEvent(Rml::Event&) override { ++count; }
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

SDL_Event motion_event(Uint32 which, float x, float y, Uint32 time) {
    SDL_Event event{};
    event.type = SDL_MOUSEMOTION;
    event.motion.which = which;
    event.motion.x = int(x);
    event.motion.y = int(y);
    event.motion.timestamp = time;
    return event;
}

SDL_Event button_event(Uint32 type, Uint32 which, Uint8 button, float x, float y, Uint32 time) {
    SDL_Event event{};
    event.type = type;
    event.button.which = which;
    event.button.button = button;
    event.button.x = int(x);
    event.button.y = int(y);
    event.button.timestamp = time;
    return event;
}

SDL_Event finger_up_event(Uint32 time) {
    SDL_Event event{};
    event.type = SDL_FINGERUP;
    event.tfinger.timestamp = time;
    return event;
}

struct Pointer {
    Rml::Context* context;
    recompui::detail::TouchScroll& touch;
    Uint32 which = SDL_TOUCH_MOUSEID;
    Uint8 button = SDL_BUTTON_LEFT;
    bool capturing = true;
    Uint32 time = 1000;
    float x = 0.0f;
    float y = 0.0f;

    bool send(const SDL_Event& event) {
        if (recompui::detail::route_touch_event(touch, context, capturing, event)) {
            return true;
        }
        if (!capturing) {
            return false;
        }
        switch (event.type) {
        case SDL_MOUSEMOTION:
            context->ProcessMouseMove(event.motion.x, event.motion.y, 0);
            break;
        case SDL_MOUSEBUTTONDOWN:
            context->ProcessMouseButtonDown(event.button.button == SDL_BUTTON_LEFT ? 0 : 1, 0);
            break;
        case SDL_MOUSEBUTTONUP:
            context->ProcessMouseButtonUp(event.button.button == SDL_BUTTON_LEFT ? 0 : 1, 0);
            break;
        default:
            break;
        }
        return false;
    }
    void down(float new_x, float new_y) {
        x = new_x;
        y = new_y;
        send(motion_event(which, x, y, time));
        send(button_event(SDL_MOUSEBUTTONDOWN, which, button, x, y, time));
    }
    bool move(float new_x, float new_y, Uint32 step_ms = 16) {
        time += step_ms;
        x = new_x;
        y = new_y;
        return send(motion_event(which, x, y, time));
    }
    void up(Uint32 wait_ms = 16) {
        time += wait_ms;
        send(button_event(SDL_MOUSEBUTTONUP, which, button, x, y, time));
        if (which == SDL_TOUCH_MOUSEID) {
            send(finger_up_event(time));
        }
    }
};

void settle(ManualClock& clock, Rml::Context* context) {
    for (int frame = 0; frame < 120; ++frame) {
        clock.now += 1.0 / 60.0;
        context->Update();
    }
}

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
    Pointer finger{context, touch};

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
    settle(clock, context);
    check(row_clicks.clicks == 2, "scroll release does not click");
    check(std::fabs(list->GetScrollTop() - 50.0f) < 0.5f, "release after a pause does not fling");
    check(hover_cleared(context), "scroll leaves no hover");

    list->SetScrollTop(0.0f);
    finger.down(100, 280);
    finger.move(100, 250, 8);
    finger.move(100, 230, 8);
    finger.move(100, 210, 8);
    const float before_pause = list->GetScrollTop();
    finger.up(100);
    settle(clock, context);
    check(std::fabs(list->GetScrollTop() - before_pause) < 0.5f, "a fast drag that rests before lifting does not fling");

    list->SetScrollTop(0.0f);
    finger.down(100, 280);
    finger.move(100, 255, 100);
    finger.move(100, 250, 100);
    finger.move(100, 245, 100);
    const float before_slow = list->GetScrollTop();
    finger.up(10);
    settle(clock, context);
    check(std::fabs(list->GetScrollTop() - before_slow) < 0.5f, "a slow drag released at once does not fling");
    list->SetScrollTop(0.0f);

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

    const float bottom = list->GetScrollHeight() - list->GetClientHeight();
    list->SetScrollTop(bottom - 50.0f);
    finger.down(100, 250);
    finger.move(100, 220);
    finger.move(100, 20, 200);
    check(std::fabs(list->GetScrollTop() - bottom) < 0.5f, "scroll clamps at the bottom");
    finger.move(100, 70, 200);
    check(std::fabs(list->GetScrollTop() - (bottom - 50.0f)) < 0.5f, "reversing at the bottom scrolls back at once");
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
        settle(clock, context);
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
    settle(clock, context);
    check(list->GetScrollTop() > before_fling + 100.0f, "fast release flings");
    list->SetScrollTop(0.0f);

    Pointer mouse{context, touch};
    mouse.which = 0;
    const int clicks_before_mouse = row_clicks.clicks;
    mouse.down(100, 250);
    check(!mouse.move(100, 200), "a real mouse drag is not consumed");
    check(!touch.is_scrolling(), "a real mouse drag does not start a touch scroll");
    mouse.up();
    check(list->GetScrollTop() == 0.0f, "a real mouse drag does not scroll the list");
    check(row_clicks.clicks == clicks_before_mouse + 1, "a real mouse click still clicks");

    finger.down(100, 250);
    check(!finger.send(motion_event(0, 100, 200, finger.time + 16)), "real mouse motion during a touch press is not consumed");
    check(!touch.is_scrolling(), "real mouse motion during a touch press does not scroll");
    finger.up();
    check(list->GetScrollTop() == 0.0f, "real mouse motion leaves the list in place");

    Pointer second_button{context, touch};
    second_button.button = SDL_BUTTON_RIGHT;
    second_button.down(100, 250);
    check(!second_button.move(100, 200), "a non-left touch button is not a scroll");
    second_button.up();
    check(list->GetScrollTop() == 0.0f, "a non-left touch button does not scroll");

    finger.down(100, 250);
    check(finger.move(100, 220), "scroll starts before capture is lost");
    finger.capturing = false;
    check(!finger.move(100, 170), "a context that stops capturing the mouse sees the event");
    check(!touch.is_scrolling(), "losing capture ends the scroll");
    finger.capturing = true;
    check(!finger.move(100, 120), "the ended scroll does not resume when capture returns");
    finger.up();
    check(list->GetScrollTop() == 0.0f, "motion after capture loss does not scroll");

    const float top = list->GetScrollTop();
    finger.down(100, 150);
    check(!finger.move(160, 160), "horizontal motion reaches RmlUi");
    finger.up();
    check(list->GetScrollTop() == top, "horizontal motion does not scroll the list");

    finger.down(100, 450);
    check(!finger.move(100, 400), "vertical drag on a horizontal strip reaches RmlUi");
    finger.up();

    EventCounter drag_starts;
    doc->GetElementById("handle")->AddEventListener(Rml::EventId::Dragstart, &drag_starts);
    finger.down(550, 50);
    check(!finger.move(550, 90), "drag handle keeps vertical motion");
    check(drag_starts.count == 1, "drag handle starts RmlUi's drag");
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

#include <RmlUi/Core.h>
#include <cstdio>
#include <thread>

#include "core/ui_screen_keyboard.h"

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

class Clock : public Rml::SystemInterface {
public:
    double GetElapsedTime() override { return 0.0; }
};

using KeyboardInterface = recompui::detail::ScreenKeyboardSystemInterface<Clock>;

const char* document_source = R"(
<rml><head><style>
body { width: 800px; height: 600px; margin: 0; padding: 0; }
input { display: block; position: absolute; left: 40px; top: 60px; width: 200px; height: 30px; }
#other { position: absolute; left: 400px; top: 60px; width: 100px; height: 30px; tab-index: auto; }
</style></head><body>
<input type="text" id="field" value=""/>
<div id="other"/>
</body></rml>)";

struct Recorder {
    bool support = true;
    bool shown = false;
    int starts = 0;
    int stops = 0;
    int carets = 0;
    SDL_Rect caret{};
    SDL_Window* asked_window = nullptr;
};

Recorder recorder;

const recompui::detail::ScreenKeyboardOps recording_ops{
    []() { return recorder.support; },
    [](SDL_Window* window) {
        recorder.asked_window = window;
        return recorder.shown;
    },
    [](const SDL_Rect& caret) {
        recorder.caret = caret;
        ++recorder.carets;
    },
    []() { ++recorder.starts; },
    []() { ++recorder.stops; },
};

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

void reset_recorder(bool support, bool shown) {
    recorder = Recorder{};
    recorder.support = support;
    recorder.shown = shown;
}

}

int main() {
    recompui::detail::ScreenKeyboardQueue queue;
    recompui::detail::ScreenKeyboardRequest request;

    check(!queue.take(request), "an empty queue has no request");

    NoRender render;
    KeyboardInterface system;
    system.SetScreenKeyboardQueue(&queue);
    Rml::SetRenderInterface(&render);
    Rml::SetSystemInterface(&system);
    if (!Rml::Initialise()) return 1;
    Rml::Context* context = Rml::CreateContext("keyboard", {800, 600});
    Rml::ElementDocument* doc = context->LoadDocumentFromMemory(document_source);
    if (!doc) return 1;
    doc->Show();
    context->Update();
    queue.take(request);

    Rml::Element* field = doc->GetElementById("field");
    field->Focus();
    context->Update();
    check(queue.take(request), "focusing a text field records a request");
    check(request.active, "focusing a text field asks for the keyboard");
    check(request.caret.x >= 40 && request.caret.y >= 60, "the caret rectangle is inside the field");
    check(request.caret.w == 1 && request.caret.h >= 1, "the caret rectangle has a usable size");
    check(!queue.take(request), "a request is taken once");

    doc->GetElementById("other")->Focus();
    context->Update();
    check(queue.take(request), "leaving the text field records a request");
    check(!request.active, "leaving the text field hides the keyboard");

    field->Focus();
    context->Update();
    doc->GetElementById("other")->Focus();
    context->Update();
    check(queue.take(request) && !request.active, "a show then hide before the main thread runs collapses to the hide");

    Rml::Shutdown();
    Rml::SetRenderInterface(nullptr);
    Rml::SetSystemInterface(nullptr);

    SDL_Window* window = reinterpret_cast<SDL_Window*>(&recorder);
    recompui::detail::ScreenKeyboardRequest show;
    show.active = true;
    show.caret = SDL_Rect{ 12, 34, 1, 20 };
    recompui::detail::ScreenKeyboardRequest hide;

    reset_recorder(false, false);
    recompui::detail::apply_screen_keyboard(show, window, recording_ops);
    recompui::detail::apply_screen_keyboard(hide, window, recording_ops);
    check(recorder.starts == 0 && recorder.stops == 0 && recorder.carets == 0,
          "without a screen keyboard no text input call is made");

    reset_recorder(true, false);
    recompui::detail::apply_screen_keyboard(show, window, recording_ops);
    check(recorder.carets == 1 && recorder.caret.x == 12 && recorder.caret.y == 34 && recorder.caret.h == 20,
          "showing sets the caret rectangle");
    check(recorder.asked_window == window, "showing asks about the given window");
    check(recorder.starts == 1 && recorder.stops == 0, "showing a hidden keyboard starts text input");

    reset_recorder(true, true);
    recompui::detail::apply_screen_keyboard(show, window, recording_ops);
    check(recorder.carets == 1 && recorder.starts == 0, "a keyboard already shown only moves the caret");

    reset_recorder(true, true);
    recompui::detail::apply_screen_keyboard(show, nullptr, recording_ops);
    check(recorder.starts == 1, "without a window text input still starts");

    reset_recorder(true, true);
    recompui::detail::apply_screen_keyboard(hide, window, recording_ops);
    check(recorder.stops == 1 && recorder.starts == 0 && recorder.carets == 0, "hiding stops text input");

    recompui::detail::ScreenKeyboardQueue shared;
    std::thread producer([&shared] {
        for (int i = 0; i < 1000; ++i) {
            shared.activate(Rml::Vector2f(float(i), 0.0f), 10.0f);
        }
        shared.deactivate();
    });
    producer.join();
    check(shared.take(request) && !request.active, "a request recorded on another thread reaches the taker");

    if (!failures) std::puts("Frontend screen keyboard: all checks passed");
    return failures ? 1 : 0;
}

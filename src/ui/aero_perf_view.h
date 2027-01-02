#pragma once

#include <array>
#include <string>

#include "aero_hud_canvas.h"
#include "aero_perf_telemetry.h"

namespace aero::perf {

class View {
public:
    bool attach(Rml::ElementDocument* document);
    void arrange(int mode, int corner);
    void write(const Snapshot& snapshot);
    void repaint() { trace_->repaint(); }

private:
    enum Field { Fps, Simulation, Scale, Frame, Render, Guest, Picture, Shaders, Textures, Audio, Backend, Peak, Count };

    struct Label {
        Rml::Element* element = nullptr;
        std::string text;
    };

    void paint_plate(hud::Painter& painter, hud::Point size) const;
    void paint_trace(hud::Painter& painter, hud::Point size) const;
    void set_text(Field field, const char* format, ...);

    Rml::ElementDocument* document_ = nullptr;
    hud::Canvas* plate_ = nullptr;
    hud::Canvas* trace_ = nullptr;
    std::array<Label, Count> labels_;
    Snapshot shown_{};
    int mode_ = -1;
    int corner_ = -1;
};

}

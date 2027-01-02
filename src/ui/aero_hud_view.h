#pragma once

#include <array>
#include <functional>
#include <string>
#include <vector>

#include "aero_hud_canvas.h"
#include "aero_hud_telemetry.h"

namespace aero::hud {

struct Options {
    int style;
    int speed_unit;
    float scale;
    float opacity;
    bool shows_splits;

    bool operator==(const Options&) const = default;
};

class View {
public:
    bool attach(Rml::ElementDocument* document);
    void update(const AeroHudFrame& frame, const AeroHudMap& map, const Options& options, float seconds);

private:
    struct Label {
        Rml::Element* element = nullptr;
        std::string text;

        void write(const std::string& value);
    };

    struct Flash {
        uint32_t serial = 0;
        float remaining = 0.0f;
    };

    struct Panel {
        Rml::Element* root = nullptr;
        Rml::Element* split = nullptr;
        Rml::Element* warning = nullptr;
        Rml::Element* view = nullptr;
        Canvas* timing_plate = nullptr;
        Canvas* split_plate = nullptr;
        Canvas* hull_plate = nullptr;
        Canvas* drive_plate = nullptr;
        Canvas* dial = nullptr;
        Canvas* warning_plate = nullptr;
        Canvas* view_plate = nullptr;
        Label rank, field, lap, clock, best, delta, damage, speed, unit, turbo, air, view_name;
        AeroHudPlayer now{};
        Flash split_flash;
        float shown_speed = 0.0f;
        float shown_damage = 0.0f;
        float shown_heat = 0.0f;
        float damage_jolt = 0.0f;
        float boost_glow = 0.0f;
        float view_remaining = 0.0f;
        int last_view = -1;
    };

    void arrange(const AeroHudFrame& frame, const Options& options);
    bool find_parts(Panel& panel);
    void assign_paint(Panel& panel);
    void start_race(Panel& panel, const AeroHudPlayer& player);
    void update_panel(Panel& panel, const AeroHudPlayer& player, float seconds);
    void write_timing(Panel& panel);
    void write_drive(Panel& panel);
    void update_map(const AeroHudMap& map);

    void paint_timing(Painter& painter, Point size) const;
    void paint_split(Painter& painter, Point size, const Panel& panel) const;
    void paint_hull(Painter& painter, Point size, const Panel& panel) const;
    void paint_drive_plate(Painter& painter, Point size) const;
    void paint_dial(Painter& painter, const Panel& panel) const;
    void paint_heat(Painter& painter, const Panel& panel) const;
    float heat_alarm(bool is_locked) const;
    void paint_warning(Painter& painter, Point size, const Panel& panel) const;
    void paint_view(Painter& painter, Point size) const;
    void paint_track(Painter& painter, Point size) const;
    void paint_markers(Painter& painter, Point size) const;
    Point map_point(AeroHudPoint world, Point size) const;
    float map_heading(float heading, Point size) const;
    bool is_minimal() const;

    Rml::ElementDocument* document_ = nullptr;
    Rml::Element* map_root_ = nullptr;
    Canvas* track_ = nullptr;
    Canvas* markers_ = nullptr;
    Label course_;
    std::array<Panel, AERO_HUD_PLAYERS> panels_;
    AeroHudFrame frame_{};
    Options options_{};
    AeroHudMapScale map_scale_{};
    std::vector<AeroHudPoint> route_;
    uint32_t map_serial_ = 0;
    int driven_ = -1;
    float time_ = 0.0f;
    bool is_arranged_ = false;
};

}

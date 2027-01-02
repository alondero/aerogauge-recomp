#include "aero_hud_view.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "aero_settings.h"

namespace aero::hud {
namespace {

constexpr Ink kPlate = ink(0x050D0F, 0.78f);
constexpr Ink kSteel = ink(0x16292B);
constexpr Ink kTeal = ink(0x12A39B);
constexpr Ink kDeepTeal = ink(0x0C4A48);
constexpr Ink kBone = ink(0xD8E0D6);
constexpr Ink kAmber = ink(0xF7A823);
constexpr Ink kRust = ink(0xD9481C);
constexpr Ink kCrimson = ink(0xF0222F);
constexpr Ink kPlasma = ink(0x4DF3FF);
constexpr Ink kRepair = ink(0x5BF06A);
constexpr Ink kBlack = ink(0x04090A);

constexpr float kPi = 3.14159265f;
constexpr float kDialTop = 1000.0f;
constexpr float kDialFrom = 1.18f * kPi;
constexpr float kDialTo = -0.02f * kPi;
const Point kDialCenter = {206.0f, 176.0f};
constexpr int kDialBlocks = 50;
constexpr int kHeatBlocks = 24;
constexpr float kSplitSeconds = 3.0f;
constexpr float kViewSeconds = 1.6f;
constexpr float kAirborneHeight = 4.0f;
constexpr float kNarrowestLayout = 1120.0f;

const std::array<const char*, 6> kCourseNames = {"CANYON RUSH", "BIKINI ISLAND", "CHINATOWN",
                                                 "NEO ARENA", "CHINATOWN JAM", "NEO SPEED WAY"};
const std::array<const char*, 3> kViewNames = {"COCKPIT", "CHASE", "FAR"};

float dial_turn(float fraction) { return kDialFrom + (kDialTo - kDialFrom) * std::clamp(fraction, 0.0f, 1.0f); }

float eased(float shown, float target, float rate, float seconds) {
    return target + (shown - target) * std::exp(-rate * seconds);
}

float pulse(float time, float per_second) { return 0.5f + 0.5f * std::sin(time * per_second * 2.0f * kPi); }

Ink heat_ink(float heat) {
    switch (aero_hud_heat_level(heat)) {
        case AERO_HEAT_COOL: return kTeal;
        case AERO_HEAT_WARM: return kAmber;
        case AERO_HEAT_HOT: return kRust;
        default: return kCrimson;
    }
}

Ink craft_ink(uint32_t rgba) { return ink(rgba >> 8); }

Canvas* canvas(Rml::Element* parent, const char* name) {
    return parent ? rmlui_dynamic_cast<Canvas*>(parent->QuerySelector(name)) : nullptr;
}

std::string whole(float value) {
    char text[16];
    std::snprintf(text, sizeof(text), "%d", int(value));
    return text;
}

void show(Rml::Element* element, bool visible) {
    const auto value = visible ? Rml::Style::Display::Block : Rml::Style::Display::None;
    if (element->GetComputedValues().display() != value) {
        element->SetProperty(Rml::PropertyId::Display, Rml::Property(value));
    }
}

void tint(Rml::Element* element, Ink color) {
    const auto level = [](float part) { return Rml::byte(part * 255.0f + 0.5f); };
    const Rml::Colourb value(level(color.red), level(color.green), level(color.blue), level(color.alpha));
    if (element->GetComputedValues().color() != value) {
        element->SetProperty(Rml::PropertyId::Color, Rml::Property(value, Rml::Unit::COLOUR));
    }
}

}

void View::Label::write(const std::string& value) {
    if (value == text) return;
    text = value;
    element->SetInnerRML(text);
}

bool View::is_minimal() const { return options_.style == HUD_STYLE_MINIMAL; }

bool View::find_parts(Panel& panel) {
    const auto part = [&](const char* name) { return panel.root->QuerySelector(name); };
    panel.split = part(".split");
    panel.warning = part(".warning");
    panel.view = part(".view");
    panel.timing_plate = canvas(part(".timing"), ".timing > .plate");
    panel.split_plate = canvas(panel.split, ".plate");
    panel.hull_plate = canvas(part(".hull"), ".plate");
    panel.drive_plate = canvas(part(".drive"), ".plate");
    panel.dial = canvas(part(".drive"), ".dial");
    panel.warning_plate = canvas(panel.warning, ".plate");
    panel.view_plate = canvas(panel.view, ".plate");
    const std::pair<Label*, const char*> labels[] = {
        {&panel.rank, ".rank"}, {&panel.field, ".field"}, {&panel.lap, ".lap"}, {&panel.clock, ".clock"},
        {&panel.best, ".best"}, {&panel.delta, ".delta"}, {&panel.damage, ".hull-value"}, {&panel.speed, ".speed"},
        {&panel.unit, ".unit"}, {&panel.turbo, ".turbo"}, {&panel.air, ".air"}, {&panel.view_name, ".view-text"}};
    for (const auto& [label, name] : labels) {
        label->element = part(name);
        if (label->element == nullptr) return false;
    }
    return panel.split && panel.warning && panel.view && panel.timing_plate && panel.split_plate && panel.hull_plate &&
           panel.drive_plate && panel.dial && panel.warning_plate && panel.view_plate;
}

void View::assign_paint(Panel& panel) {
    panel.timing_plate->set_paint([this](Painter& p, Point size) { paint_timing(p, size); });
    panel.split_plate->set_paint([this, &panel](Painter& p, Point size) { paint_split(p, size, panel); });
    panel.hull_plate->set_paint([this, &panel](Painter& p, Point size) { paint_hull(p, size, panel); });
    panel.drive_plate->set_paint([this](Painter& p, Point size) { paint_drive_plate(p, size); });
    panel.dial->set_paint([this, &panel](Painter& p, Point) { paint_dial(p, panel); });
    panel.warning_plate->set_paint([this, &panel](Painter& p, Point size) { paint_warning(p, size, panel); });
    panel.view_plate->set_paint([this](Painter& p, Point size) { paint_view(p, size); });
}

bool View::attach(Rml::ElementDocument* document) {
    *this = {};
    document_ = document;
    Rml::Element* first = document->GetElementById("player-1");
    map_root_ = document->GetElementById("map");
    if (first == nullptr || map_root_ == nullptr) return false;
    Rml::Element* second = first->GetParentNode()->AppendChild(document->CreateElement("div"));
    second->SetId("player-2");
    second->SetClass("player", true);
    second->SetInnerRML(first->GetInnerRML());
    panels_[0].root = first;
    panels_[1].root = second;
    for (Panel& panel : panels_) {
        if (!find_parts(panel)) return false;
        assign_paint(panel);
    }
    course_.element = map_root_->QuerySelector(".course");
    track_ = canvas(map_root_, ".track");
    markers_ = canvas(map_root_, ".markers");
    if (!course_.element || !track_ || !markers_) return false;
    track_->set_paint([this](Painter& p, Point size) { paint_track(p, size); });
    markers_->set_paint([this](Painter& p, Point size) { paint_markers(p, size); });
    return true;
}

void View::arrange(const AeroHudFrame& frame, const Options& options) {
    const Rml::Context* context = document_->GetContext();
    const float density = context ? context->GetDensityIndependentPixelRatio() : 1.0f;
    const float width = context ? float(context->GetDimensions().x) / density : 1920.0f;
    const float scale = std::min(options.scale, width / kNarrowestLayout);
    const Rml::Property size(scale * 16.0f, Rml::Unit::DP);
    const Rml::Property* current = document_->GetLocalProperty(Rml::PropertyId::FontSize);
    if (current == nullptr || *current != size) document_->SetProperty(Rml::PropertyId::FontSize, size);
    if (is_arranged_ && options == options_ && frame.is_versus == frame_.is_versus &&
        frame.is_ranked == frame_.is_ranked) return;
    document_->SetProperty(Rml::PropertyId::Opacity, Rml::Property(options.opacity, Rml::Unit::NUMBER));
    document_->SetClass("minimal", options.style == HUD_STYLE_MINIMAL);
    document_->SetClass("versus", frame.is_versus);
    document_->SetClass("unranked", !frame.is_ranked);
    show(panels_[1].root, frame.is_versus);
    options_ = options;
    is_arranged_ = true;
    for (Panel& panel : panels_) {
        for (Canvas* plate : {panel.timing_plate, panel.drive_plate, panel.hull_plate, panel.dial}) plate->repaint();
    }
}

void View::update(const AeroHudFrame& frame, const AeroHudMap& map, const Options& options, float seconds) {
    const bool is_new_race = frame.race_serial != frame_.race_serial || frame.is_versus != frame_.is_versus;
    seconds = std::clamp(seconds, 0.0f, 0.25f);
    time_ = std::fmod(time_ + seconds, 3600.0f);
    arrange(frame, options);
    frame_ = frame;
    for (int i = 0; i < (frame.is_versus ? 2 : 1); ++i) {
        if (is_new_race) {
            start_race(panels_[i], frame.players[i]);
        }
        update_panel(panels_[i], frame.players[i], seconds);
    }
    update_map(map);
}

void View::start_race(Panel& panel, const AeroHudPlayer& player) {
    panel.now = player;
    panel.split_flash = {player.split_serial, 0.0f};
    panel.last_view = -1;
    panel.view_remaining = 0.0f;
    panel.shown_speed = std::max(player.kilometers_per_hour, 0.0f);
    panel.shown_damage = player.damage;
    panel.shown_heat = player.heat;
    panel.damage_jolt = 0.0f;
    panel.boost_glow = 0.0f;
}

void View::write_timing(Panel& panel) {
    const AeroHudPlayer& now = panel.now;
    char text[16];
    panel.rank.write(whole(now.rank));
    panel.field.write("/" + whole(frame_.car_count));
    const int lap = std::max<int>(now.lap, 1);
    panel.lap.write(frame_.is_endless ? whole(lap) : whole(std::min<int>(lap, frame_.laps)) + "/" + whole(frame_.laps));
    aero_hud_format_time(frame_.is_endless ? now.lap_microseconds : frame_.race_microseconds, text);
    panel.clock.write(text);
    if (now.best_lap_microseconds != 0) aero_hud_format_time(now.best_lap_microseconds, text);
    else std::snprintf(text, sizeof(text), "--:--.---");
    panel.best.write(text);
    if (!is_minimal()) {
        const bool blinks = frame_.is_time_short && pulse(time_, 2.0f) > 0.5f;
        tint(panel.clock.element, blinks ? kCrimson : kAmber);
    }
    if (now.has_split_delta) {
        aero_hud_format_delta(now.split_delta_milliseconds, text);
        panel.delta.write(text);
    }
}

void View::write_drive(Panel& panel) {
    const AeroHudPlayer& now = panel.now;
    panel.speed.write(whole(aero_hud_shown_speed(panel.shown_speed, options_.speed_unit)));
    panel.unit.write(options_.speed_unit == HUD_SPEED_MPH ? "MPH" : "KM/H");
    const bool is_locked = aero_hud_heat_level(now.heat) == AERO_HEAT_LOCKED;
    panel.turbo.write(now.boost > 0.0f ? "BOOST" : is_locked ? "HOT" : "TURBO");
    tint(panel.turbo.element, now.boost > 0.0f || is_locked ? kBlack : kTeal);
    const bool is_flying = now.altitude > kAirborneHeight && !now.is_wrecked;
    if (is_flying) panel.air.write("AIR " + whole(now.altitude) + "M");
    show(panel.air.element, is_flying && !is_minimal());
}

void View::update_panel(Panel& panel, const AeroHudPlayer& player, float seconds) {
    if (player.damage > panel.now.damage + 0.5f) panel.damage_jolt = 1.0f;
    panel.now = player;
    panel.shown_speed = eased(panel.shown_speed, std::max(player.kilometers_per_hour, 0.0f), 14.0f, seconds);
    panel.shown_damage = eased(panel.shown_damage, player.damage, 9.0f, seconds);
    panel.shown_heat = eased(panel.shown_heat, player.heat, 12.0f, seconds);
    panel.damage_jolt = std::max(panel.damage_jolt - seconds * 3.0f, 0.0f);
    panel.boost_glow = eased(panel.boost_glow, player.boost > 0.0f ? 1.0f : 0.0f, 10.0f, seconds);

    if (player.split_serial != panel.split_flash.serial) {
        panel.split_flash = {player.split_serial, kSplitSeconds};
        panel.split_plate->repaint();
    }
    panel.split_flash.remaining = std::max(panel.split_flash.remaining - seconds, 0.0f);
    show(panel.split, options_.shows_splits && player.has_split_delta && panel.split_flash.remaining > 0.0f);

    if (panel.last_view >= 0 && panel.last_view != player.view) panel.view_remaining = kViewSeconds;
    panel.last_view = player.view;
    panel.view_remaining = std::max(panel.view_remaining - seconds, 0.0f);
    panel.view_name.write(kViewNames[std::min<size_t>(player.view, kViewNames.size() - 1)]);
    show(panel.view, panel.view_remaining > 0.0f);

    const bool is_turned = player.turn_around != AERO_TURN_NONE && !player.is_wrecked;
    show(panel.warning, is_turned);
    if (is_turned) panel.warning_plate->repaint();

    write_timing(panel);
    write_drive(panel);
    panel.damage.write(whole(player.damage));
    panel.dial->repaint();
    panel.hull_plate->repaint();
}

Point View::map_point(AeroHudPoint world, Point size) const {
    AeroHudPoint place = aero_hud_place_on_map(&map_scale_, world);
    if (frame_.is_mirrored) place.x = 1.0f - place.x;
    return {place.x * size.x, place.y * size.y};
}

float View::map_heading(float heading, Point size) const {
    const float east = std::cos(heading), south = std::sin(heading);
    const float across = map_scale_.is_turned ? south : east;
    const float down = map_scale_.is_turned ? -east : south;
    return std::atan2(down * size.y, (frame_.is_mirrored ? -across : across) * size.x);
}

void View::update_map(const AeroHudMap& map) {
    const bool is_turned = frame_.course == 2 || frame_.course == 4;
    if (map.serial != map_serial_) {
        map_serial_ = map.serial;
        route_.assign(map.points, map.points + map.count);
        map_scale_ = aero_hud_fit_map(route_.data(), int(route_.size()), is_turned);
        driven_ = -1;
    }
    course_.write(kCourseNames[std::min<size_t>(frame_.course, kCourseNames.size() - 1)]);
    const int driven = frame_.is_versus ? 0 : int(frame_.players[0].progress * float(route_.size()));
    if (driven != driven_) {
        driven_ = driven;
        track_->repaint();
    }
    markers_->repaint();
}

void View::paint_timing(Painter& p, Point size) const {
    if (is_minimal()) return;
    const float left = frame_.is_ranked ? 0.0f : 104.0f;
    const float right = size.x;
    const float bottom = size.y;
    const auto plate = {Point{left + 14, 0}, Point{right, 0}, Point{right, bottom - 34}, Point{right - 30, bottom},
                        Point{left, bottom}, Point{left, 16}};
    p.polygon(plate, kPlate);
    p.polygon({{left, 16}, {left + 14, 0}, {right, 0}, {right, 5}, {left + 17, 5}, {left + 5, 19}, {left + 5, bottom},
               {left, bottom}}, kTeal);
    p.polygon({{right - 30, bottom}, {right, bottom - 34}, {right, bottom - 24}, {right - 21, bottom}}, kRust);
    if (frame_.is_ranked) {
        p.polygon({{121, 11}, {126, 11}, {112, bottom - 10}, {107, bottom - 10}}, kSteel);
        p.bolt({14, bottom - 12}, 4.5f, kSteel);
    }
    p.slab(132, 11, 58, 17, 7, kTeal);
    p.slab(125, 86, 58, 17, 7, kTeal.faded(0.75f));
    p.barcode(120, bottom - 27, 104, 12, 77, kBone.faded(0.5f));
    p.hazard(right - 92, bottom - 27, 48, 11, 7, 6, kAmber.faded(0.75f));
    p.bolt({right - 13, 16}, 4.5f, kSteel);
    p.grime(plate, 0.9f);
}

void View::paint_split(Painter& p, Point size, const Panel& panel) const {
    const bool is_faster = panel.now.split_delta_milliseconds < 0;
    const Ink color = is_faster ? kRepair : kCrimson;
    p.polygon({{12, 0}, {size.x, 0}, {size.x - 16, size.y}, {0, size.y}}, color);
    p.polygon({{size.x + 4, 0}, {size.x + 12, 0}, {size.x - 4, size.y}, {size.x - 12, size.y}}, color.faded(0.6f));
    p.grime({{12, 0}, {size.x, 0}, {size.x - 16, size.y}, {0, size.y}}, 0.8f);
}

void View::paint_hull(Painter& p, Point size, const Panel& panel) const {
    constexpr int blocks = 32;
    const float fraction = std::clamp(panel.shown_damage / 100.0f, 0.0f, 1.0f);
    const float jolt = panel.damage_jolt > 0.0f ? std::sin(panel.damage_jolt * 40.0f) * 4.0f * panel.damage_jolt : 0.0f;
    const bool is_critical = fraction >= 0.75f;
    const float right = size.x;
    if (!is_minimal()) {
        const Ink edge = panel.now.is_repairing ? kRepair : is_critical ? blend(kRust, kCrimson, pulse(time_, 2.0f)) : kTeal;
        p.polygon({{0, 0}, {right, 0}, {right - 22, size.y}, {22, size.y}}, kPlate);
        p.polygon({{0, 0}, {right, 0}, {right - 3, 5}, {3, 5}}, edge);
        p.slab(16, 6, 88, 17, 0, edge);
        if (is_critical) p.hazard(112, 9, 180, 11, 10, 7, kAmber.faded(0.9f));
        else p.barcode(112, 9, 110, 10, 31, kBone.faded(0.3f));
        p.grime({{0, 0}, {right, 0}, {right - 22, size.y}, {22, size.y}}, 0.9f);
    }
    const float left = 26.0f + jolt;
    const float span = (right - 56.0f) / float(blocks);
    for (int i = 0; i < blocks; ++i) {
        const float place = (float(i) + 0.5f) / float(blocks);
        Ink color = blend(kAmber, kCrimson, std::clamp(place * 1.3f, 0.0f, 1.0f));
        if (panel.damage_jolt > 0.0f) color = blend(color, kBone, panel.damage_jolt);
        if (panel.now.is_repairing) color = blend(kRepair, kBone, pulse(time_ - place * 0.8f, 1.6f) * 0.7f);
        const bool is_lit = place < fraction;
        const bool is_swept = panel.now.is_repairing && !is_lit && pulse(time_ - place * 0.8f, 1.6f) > 0.93f;
        p.slab(left + float(i) * span, 28, span - 3.0f, 17, 6, is_lit ? color : is_swept ? kRepair.faded(0.7f) : kDeepTeal.faded(0.7f));
    }
}

void View::paint_drive_plate(Painter& p, Point size) const {
    if (is_minimal()) return;
    const float right = size.x;
    const float bottom = size.y;
    p.polygon({{96, 74}, {150, 24}, {270, 24}, {right - 14, 104}, {right, 196}, {right, bottom - 76}, {right - 50, bottom - 26},
               {150, bottom - 26}, {58, 250}, {42, 160}}, kPlate);
    p.polygon({{58, 250}, {150, bottom - 26}, {right - 50, bottom - 26}, {right - 56, bottom - 18}, {146, bottom - 18}, {46, 250}}, kSteel);
    p.hazard(160, bottom - 43, 150, 11, 11, 8, kAmber.faded(0.8f));
    p.barcode(296, bottom - 62, 44, 12, 1997, kBone.faded(0.45f));
    p.bolt({right - 14, 200}, 5, kSteel);
    p.bolt({70, 244}, 5, kSteel);
    p.slab(124, 128, 166, 84, 0, kBlack.faded(0.55f));
    for (float y = 130; y < 212; y += 5) p.rect(124, y, 166, 1.4f, kAmber.faded(0.1f));
    p.line({124, 128}, {290, 128}, 2, kAmber.faded(0.5f));
    p.line({124, 212}, {290, 212}, 2, kAmber.faded(0.5f));
    p.grime({{96, 74}, {150, 24}, {270, 24}, {right - 14, 104}, {right, 196}, {right, bottom - 76}, {right - 50, bottom - 26},
             {150, bottom - 26}, {58, 250}, {42, 160}}, 1.0f);
}

float View::heat_alarm(bool is_locked) const { return is_locked ? 0.45f + 0.55f * pulse(time_, 4.0f) : 1.0f; }

void View::paint_heat(Painter& p, const Panel& panel) const {
    const Ink heat_color = heat_ink(panel.now.heat);
    const bool is_locked = aero_hud_heat_level(panel.now.heat) == AERO_HEAT_LOCKED;
    const float alarm = heat_alarm(is_locked);
    for (int i = 0; i < kHeatBlocks; ++i) {
        const float place = (float(i) + 0.5f) / float(kHeatBlocks);
        const float from = dial_turn(float(i) / float(kHeatBlocks)) - 0.02f;
        const float to = dial_turn(float(i + 1) / float(kHeatBlocks)) + 0.02f;
        const bool is_lit = place * 100.0f < panel.shown_heat;
        const bool is_limit = place * 100.0f > float(AERO_HUD_TURBO_LIMIT);
        p.arc({kDialCenter, 90.0f, 99.0f}, from, to,
              is_lit ? heat_color.faded(alarm) : is_limit ? kCrimson.faded(0.35f) : kSteel);
    }
}

void View::paint_dial(Painter& p, const Panel& panel) const {
    const float fraction = panel.shown_speed / kDialTop;
    const float boost = panel.boost_glow;
    const float flicker = boost * (0.55f + 0.45f * pulse(time_, 7.0f));
    const auto outer_at = [&](float place) { return 128.0f + place * 32.0f; };
    for (int i = 0; i < kDialBlocks; ++i) {
        const float place = (float(i) + 0.5f) / float(kDialBlocks);
        const float from = dial_turn(float(i) / float(kDialBlocks)) - 0.011f;
        const float to = dial_turn(float(i + 1) / float(kDialBlocks)) + 0.011f;
        const ArcBand band{kDialCenter, is_minimal() ? outer_at(place) - 12.0f : 106.0f, outer_at(place)};
        const bool is_lit = place <= fraction;
        Ink color = place < 0.55f ? blend(kDeepTeal, kTeal, place / 0.55f)
                                  : blend(kTeal, place > 0.8f ? kRust : kAmber, std::min((place - 0.55f) / 0.25f, 1.0f));
        color = blend(color, kPlasma, flicker);
        p.arc(band, from, to, is_lit ? color : kSteel.faded(0.75f));
    }
    if (boost > 0.02f) {
        const ArcBand glow{kDialCenter, 166.0f, 171.0f + 4.0f * flicker};
        p.arc(glow, dial_turn(0.0f), dial_turn(panel.now.boost), kPlasma.faded(boost));
    }
    paint_heat(p, panel);
    if (is_minimal()) return;

    for (int i = 0; i <= 10; ++i) {
        const float turn = dial_turn(float(i) / 10.0f);
        p.arc({kDialCenter, 100.0f, 165.0f}, turn + 0.008f, turn - 0.008f, kBlack);
    }
    const float turn = dial_turn(fraction);
    const auto at = [&](float radius, float offset) {
        return Point{kDialCenter.x + std::cos(turn) * radius - std::sin(turn) * offset,
                     kDialCenter.y - std::sin(turn) * radius - std::cos(turn) * offset};
    };
    const Ink needle = blend(kAmber, kBone, flicker);
    p.polygon({at(84, 7), at(174, 2), at(174, -2), at(84, -7)}, kBlack);
    p.polygon({at(86, 4.5f), at(172, 1.2f), at(172, -1.2f), at(86, -4.5f)}, needle);

    const float roll = std::clamp(panel.now.roll, -1.0f, 1.0f);
    for (const float side : {0.0f, kPi}) {
        const float turned = side + roll;
        p.arc({kDialCenter, 72.0f, 86.0f}, turned - 0.035f, turned + 0.035f, kBone.faded(0.7f));
    }
    const bool is_boosting = panel.now.boost > 0.0f;
    const bool is_locked = aero_hud_heat_level(panel.now.heat) == AERO_HEAT_LOCKED;
    if (is_boosting) p.slab(146, 231, 122, 24, 8, blend(kPlasma, kBone, flicker * 0.5f));
    else if (is_locked) p.slab(146, 231, 122, 24, 8, kCrimson.faded(heat_alarm(is_locked)));
    else {
        p.slab(146, 231, 122, 24, 8, kBlack.faded(0.7f));
        p.outline({{154, 231}, {276, 231}, {268, 255}, {146, 255}}, 2, kTeal.faded(0.7f));
    }
}

void View::paint_warning(Painter& p, Point size, const Panel& panel) const {
    const float right = size.x;
    const float blink = 0.55f + 0.45f * pulse(time_, 2.5f);
    p.polygon({{24, 0}, {right, 0}, {right - 24, size.y}, {0, size.y}}, blend(kBlack, kCrimson, blink * 0.75f).faded(0.9f));
    p.hazard(20, 0, right - 24, 9, 16, 6, kAmber);
    p.hazard(4, size.y - 9, right - 32, 9, 16, 6, kAmber);
    const bool points_left = (panel.now.turn_around == AERO_TURN_LEFT) != (frame_.is_mirrored != 0);
    for (int i = 0; i < 3; ++i) {
        const float x = points_left ? 76.0f - float(i) * 18.0f : right - 76.0f + float(i) * 18.0f;
        const float reach = points_left ? -14.0f : 14.0f;
        const float shine = pulse(time_ - float(i) * 0.12f, 2.5f);
        p.polygon({{x, 20}, {x + reach, size.y / 2}, {x, size.y - 20}, {x - reach * 0.6f, size.y - 20},
                   {x + reach * 0.4f, size.y / 2}, {x - reach * 0.6f, 20}}, kAmber.faded(0.3f + 0.7f * shine));
    }
    p.grime({{24, 0}, {right * 0.5f, 0}, {right * 0.5f, size.y}, {0, size.y}}, 0.8f);
}

void View::paint_view(Painter& p, Point size) const {
    p.polygon({{12, 0}, {size.x, 0}, {size.x - 12, size.y}, {0, size.y}}, kPlate);
    p.polygon({{12, 0}, {size.x, 0}, {size.x - 2, 4}, {10, 4}}, kTeal);
    p.grime({{12, 0}, {size.x, 0}, {size.x - 12, size.y}, {0, size.y}}, 0.9f);
}

void View::paint_track(Painter& p, Point size) const {
    for (const float corner : {0.0f, 1.0f}) {
        const float x = corner * size.x;
        const float inward = corner == 0.0f ? 1.0f : -1.0f;
        p.polygon({{x, 0}, {x + inward * 26, 0}, {x + inward * 21, 5}, {x + inward * 5, 5}, {x + inward * 5, 21}, {x, 26}},
                  kTeal.faded(0.8f));
        p.polygon({{x, size.y}, {x + inward * 26, size.y}, {x + inward * 21, size.y - 5}, {x + inward * 5, size.y - 5},
                   {x + inward * 5, size.y - 21}, {x, size.y - 26}}, kTeal.faded(0.8f));
    }
    if (route_.size() < 3) return;
    std::vector<Point> points;
    points.reserve(route_.size());
    for (const AeroHudPoint& world : route_) points.push_back(map_point(world, size));
    p.path(points, 15, kBlack.faded(0.72f), true);
    p.path(points, 7, kBone, true);
    const size_t driven = std::min(size_t(std::max(driven_, 0)) + 1, points.size());
    if (driven > 1) p.path(std::span(points).first(driven), 7, kTeal, false);

    const Point along = points[1] - points[0];
    const float length = std::max(std::hypot(along.x, along.y), 1e-3f);
    const Point side = Point{-along.y, along.x} * (11.0f / length);
    p.line(points[0] - side, points[0] + side, 5, kRust);
}

void View::paint_markers(Painter& p, Point size) const {
    const auto gem = [&](Point at, float radius, Ink color) {
        p.polygon({{at.x, at.y - radius}, {at.x + radius, at.y}, {at.x, at.y + radius}, {at.x - radius, at.y}}, color);
    };
    const int players = frame_.is_versus ? 2 : 1;
    for (int i = std::min<int>(frame_.car_count, AERO_HUD_CARS) - 1; i >= players; --i) {
        const AeroHudMarker& car = frame_.cars[i];
        if (!car.is_visible) continue;
        const Point at = map_point(car.position, size);
        if (car.rank == 1) gem(at, 12, kAmber);
        gem(at, 9, kBlack);
        gem(at, 6.5f, craft_ink(car.color));
    }
    for (int i = std::min<int>(players, frame_.car_count) - 1; i >= 0; --i) {
        const AeroHudMarker& car = frame_.cars[i];
        const Point at = map_point(car.position, size);
        const float turn = map_heading(car.heading, size);
        const auto corner = [&](float along, float across) {
            return Point{at.x + std::cos(turn) * along - std::sin(turn) * across,
                         at.y + std::sin(turn) * along + std::cos(turn) * across};
        };
        const float wave = std::fmod(time_ * 1.2f, 1.0f);
        const Ink color = i == 0 ? kAmber : kPlasma;
        p.arc({at, 10.0f + wave * 14.0f, 12.0f + wave * 14.0f}, 0.0f, 2.0f * kPi, color.faded(0.7f * (1.0f - wave)));
        p.polygon({corner(18, 0), corner(-12, 13), corner(-6, 0)}, kBlack);
        p.polygon({corner(18, 0), corner(-6, 0), corner(-12, -13)}, kBlack);
        p.polygon({corner(13, 0), corner(-8.5f, 9), corner(-3.5f, 0)}, color);
        p.polygon({corner(13, 0), corner(-3.5f, 0), corner(-8.5f, -9)}, blend(color, kBlack, 0.3f));
    }
}

}

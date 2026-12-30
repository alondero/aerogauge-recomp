#include "aero_flight_coach.h"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <optional>
#include <string>

#include "aero_config.h"
#include "aero_driving_assists.h"
#include "aero_settings.h"
#include "elements/ui_container.h"
#include "elements/ui_document.h"
#include "elements/ui_label.h"
#include "recompinput/players.h"
#include "recompinput/profiles.h"
#include "recompui/recompui.h"

namespace aero::menu {
namespace {

using namespace recompui;
using recompinput::GameInput;
using recompinput::InputField;

constexpr size_t kPieces = 5;

struct Message {
    std::array<std::string, kPieces> pieces;
    theme::color accent;
    bool has_bar;
};

struct Panel {
    ContextId context = ContextId::null();
    Element* frame = nullptr;
    std::array<Element*, kPieces> pieces{};
    Element* track = nullptr;
    Element* bar = nullptr;
    AeroHint hint = AERO_HINT_NONE;
    std::array<std::string, kPieces> text;
    int bar_percent = -1;
};

Panel panel;

constexpr bool is_glyph(size_t piece) { return piece % 2 == 1; }

int active_profile() {
    using namespace recompinput;
    if (players::uses_single_player_input()) {
        return SDL_NumJoysticks() > 0 ? profiles::get_sp_controller_profile_index()
                                      : profiles::get_sp_keyboard_profile_index();
    }
    if (!players::get_player_is_assigned(0)) return -1;
    return profiles::get_input_profile_for_player(0, players::get_player_input_device(0));
}

std::optional<GameInput> input_for(uint16_t button) {
    static constexpr std::array<std::pair<uint16_t, GameInput>, 8> buttons{{
        {0x8000, GameInput::A}, {0x4000, GameInput::B}, {0x2000, GameInput::Z}, {0x0010, GameInput::R},
        {0x0008, GameInput::C_UP}, {0x0004, GameInput::C_DOWN}, {0x0002, GameInput::C_LEFT},
        {0x0001, GameInput::C_RIGHT}}};
    for (const auto& [mask, input] : buttons) if ((button & mask) != 0) return input;
    return std::nullopt;
}

std::string binding_for(uint16_t button) {
    const auto input = input_for(button);
    const int profile = active_profile();
    if (!input || profile < 0) return "";
    for (size_t i = 0; i < recompinput::num_bindings_per_input; ++i) {
        const auto field = recompinput::profiles::get_input_binding(profile, *input, i);
        if (!field.is_empty()) return field.to_string();
    }
    return "";
}

std::string pedal(uint16_t button, SDL_GameControllerAxis trigger) {
    if (aero_setting_int(AERO_SETTING_ANALOG_TRIGGERS) != 0 && SDL_NumJoysticks() > 0)
        return InputField::controller_analog(trigger).to_string();
    return binding_for(button);
}

Message describe(const AeroCoachDisplay& display) {
    constexpr uint16_t turbo_button = 0x0010;
    using theme::color;
    const auto throttle = [&] { return pedal(display.accelerate_button, SDL_CONTROLLER_AXIS_TRIGGERRIGHT); };
    const auto brake = [&] { return pedal(display.brake_button, SDL_CONTROLLER_AXIS_TRIGGERLEFT); };
    switch (display.view.hint) {
        case AERO_HINT_HOLD_FOR_LAUNCH:
            return {{"Boost start: hold", throttle(), "and", brake(), "until GO"}, color::Warning, true};
        case AERO_HINT_RELEASE_FOR_LAUNCH: return {{"GO! Let go of", brake(), "", "", ""}, color::Success, true};
        case AERO_HINT_LAUNCHED: return {{"BOOST START", "", "", "", ""}, color::Success, false};
        case AERO_HINT_SLIDE: return {{"Keep turning until you slide sideways", "", "", "", ""}, color::Secondary, false};
        case AERO_HINT_TAP_THROTTLE:
            return {{"Turbo ready: let go of", throttle(), "then press it again", "", ""}, color::Warning, false};
        case AERO_HINT_PRESS_TURBO: return {{"Turbo ready: press", binding_for(turbo_button), "", "", ""}, color::Warning, false};
        case AERO_HINT_TURBO: return {{"TURBO", "", "", "", ""}, color::Success, false};
        case AERO_HINT_HOT: return {{"Engine hot: hold off Turbo", "", "", "", ""}, color::Danger, true};
        case AERO_HINT_OVERHEATED:
            return {{"Overheated: no Turbo until it cools. Water cools it faster", "", "", "", ""}, color::Danger, true};
        case AERO_HINT_WATER_COOLING: return {{"COOLING 4x over water", "", "", "", ""}, color::Secondary, true};
        default: return {};
    }
}

void create_panel() {
    panel.context = create_context();
    panel.context.open();
    panel.context.set_captures_input(false);
    panel.context.set_captures_mouse(false);
    auto* root = panel.context.create_element<Element>(panel.context.get_root_element());
    root->set_position(Position::Absolute);
    root->set_left(0);
    root->set_right(0);
    root->set_top(18, Unit::Percent);
    root->set_display(Display::Flex);
    root->set_justify_content(JustifyContent::Center);

    panel.frame = panel.context.create_element<Element>(root);
    panel.frame->set_display(Display::Flex);
    panel.frame->set_flex_direction(FlexDirection::Column);
    panel.frame->set_padding(18);
    panel.frame->set_padding_left(32);
    panel.frame->set_padding_right(32);
    panel.frame->set_background_color(Color{8, 10, 20, 190});
    panel.frame->set_border_radius(theme::border::radius_md);
    panel.frame->set_border_left_width(6);

    auto* row = panel.context.create_element<Element>(panel.frame);
    row->set_display(Display::Flex);
    row->set_flex_direction(FlexDirection::Row);
    row->set_align_items(AlignItems::Center);
    row->set_justify_content(JustifyContent::Center);
    row->set_gap(14);
    for (size_t i = 0; i < kPieces; ++i) {
        panel.pieces[i] = panel.context.create_element<Element>(row, 0, "div", true);
        if (is_glyph(i)) {
            panel.pieces[i]->set_font_family("promptfont");
            panel.pieces[i]->set_font_size(48);
            panel.pieces[i]->set_line_height(48);
            panel.pieces[i]->set_font_weight(400);
        } else {
            panel.pieces[i]->set_font_size(32);
            panel.pieces[i]->set_line_height(48);
            panel.pieces[i]->set_font_weight(700);
        }
        panel.pieces[i]->set_white_space(WhiteSpace::Nowrap);
        panel.pieces[i]->set_color(Color{255, 255, 255, 255});
    }

    panel.track = panel.context.create_element<Element>(panel.frame);
    panel.track->set_height(8);
    panel.track->set_margin_top(14);
    panel.track->set_border_radius(4);
    panel.track->set_background_color(theme::color::WhiteA20);
    panel.bar = panel.context.create_element<Element>(panel.track);
    panel.bar->set_height(8);
    panel.bar->set_border_radius(4);
    panel.context.close();
}

bool is_race_running(unsigned tick) {
    using clock = std::chrono::steady_clock;
    static unsigned last_tick = 0;
    static clock::time_point last_change{};
    if (tick != last_tick) {
        last_tick = tick;
        last_change = clock::now();
    }
    return clock::now() - last_change < std::chrono::milliseconds(250);
}

void write_message(const AeroCoachDisplay& display) {
    const Message message = describe(display);
    const bool is_new = display.view.hint != panel.hint || message.pieces != panel.text;
    const int percent = std::clamp(int(display.view.progress * 100.0f), 0, 100);
    if (!is_new && percent == panel.bar_percent) return;
    panel.context.open();
    if (is_new) {
        for (size_t i = 0; i < kPieces; ++i) {
            panel.pieces[i]->set_text(message.pieces[i]);
            panel.pieces[i]->set_display(message.pieces[i].empty() ? Display::None : Display::Block);
        }
        panel.frame->set_border_left_color(message.accent);
        panel.track->set_display(message.has_bar ? Display::Block : Display::None);
        panel.bar->set_background_color(message.accent);
        panel.hint = display.view.hint;
        panel.text = message.pieces;
    }
    panel.bar->set_width(float(percent), Unit::Percent);
    panel.bar_percent = percent;
    panel.context.close();
}

}

bool update_flight_coach(bool menu_open) {
    const AeroCoachDisplay display = aero_assists_coach_display();
    const bool visible = !menu_open && is_race_running(display.tick) && display.view.hint != AERO_HINT_NONE;
    if (!visible) {
        if (panel.context != ContextId::null() && is_context_shown(panel.context)) hide_context(panel.context);
        return false;
    }
    if (panel.context == ContextId::null()) create_panel();
    write_message(display);
    if (!is_context_shown(panel.context)) show_context(panel.context, "");
    return true;
}

void sync_flight_coach_lessons() {
    static int saved = -1;
    static int coach_mode = -1;
    const int stored = aero_setting_int(AERO_SETTING_FLIGHT_COACH_LEARNED);
    const int mode = aero_setting_int(AERO_SETTING_FLIGHT_COACH);
    const bool turned_on = coach_mode == FLIGHT_COACH_OFF && mode != FLIGHT_COACH_OFF;
    if (saved < 0 || turned_on) {
        const int learned = turned_on ? 0 : stored;
        aero_assists_restore_lessons(unsigned(learned));
        if (learned != stored) aero::config::set_setting(AERO_SETTING_FLIGHT_COACH_LEARNED, float(learned));
        saved = learned;
    }
    coach_mode = mode;
    const int learned = int(aero_assists_learned_lessons());
    if (learned == saved) return;
    saved = learned;
    aero::config::set_setting(AERO_SETTING_FLIGHT_COACH_LEARNED, float(learned));
}

void destroy_flight_coach() { panel = {}; }

}

#pragma once

#include <charconv>
#include <optional>
#include <string_view>
#include <vector>

namespace aero::action_script {

enum class Action { Restart, MenuOpen, CheckFreeze, MenuClose, LookBehind, LookAhead, CheckSpeed, ExpectFaster, ExpectSlower,
                    OneLap };

struct Event {
    int vi;
    Action action;
    bool operator==(const Event&) const = default;
};

inline std::optional<Action> action_named(std::string_view name) {
    if (name == "restart") return Action::Restart;
    if (name == "menu_open") return Action::MenuOpen;
    if (name == "check_freeze") return Action::CheckFreeze;
    if (name == "menu_close") return Action::MenuClose;
    if (name == "look_behind") return Action::LookBehind;
    if (name == "look_ahead") return Action::LookAhead;
    if (name == "check_speed") return Action::CheckSpeed;
    if (name == "expect_faster") return Action::ExpectFaster;
    if (name == "expect_slower") return Action::ExpectSlower;
    if (name == "one_lap") return Action::OneLap;
    return std::nullopt;
}

inline std::optional<std::vector<Event>> parse(std::string_view text) {
    std::vector<Event> events;
    while (!text.empty()) {
        const auto end = text.find(',');
        const auto entry = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        const auto colon = entry.find(':');
        if (colon == std::string_view::npos) return std::nullopt;
        int vi = 0;
        const auto* number_end = entry.data() + colon;
        const auto number = std::from_chars(entry.data(), number_end, vi);
        const auto action = action_named(entry.substr(colon + 1));
        if (number.ec != std::errc{} || number.ptr != number_end || vi < 0 || !action) return std::nullopt;
        if (!events.empty() && vi < events.back().vi) return std::nullopt;
        events.push_back({vi, *action});
    }
    return events;
}

}

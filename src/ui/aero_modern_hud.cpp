#include "aero_modern_hud.h"

#include <chrono>

#include "aero_hud_view.h"
#include "aero_log.h"
#include "aero_settings.h"
#include "recompui/recompui.h"
#include "util/file.h"

namespace aero::menu {
namespace {

using namespace recompui;
using Clock = std::chrono::steady_clock;

struct Display {
    ContextId context = ContextId::null();
    hud::View view;
    AeroHudFrame frame{};
    AeroHudMap map{};
    Clock::time_point last_update{};
    Clock::time_point last_change{};
    bool is_broken = false;
};

Display display;

bool is_race_live() {
    const uint32_t shown = display.frame.serial;
    const bool is_live = aero_hud_latest(&display.frame) != 0;
    const auto now = Clock::now();
    if (display.frame.serial != shown) display.last_change = now;
    return is_live && now - display.last_change < std::chrono::milliseconds(500);
}

bool create_display() {
    if (display.is_broken) return false;
    hud::register_canvas();
    display.context = create_context(file::get_asset_path("hud/hud_modern.rml"));
    Rml::ElementDocument* document = display.context.get_document();
    if (document == nullptr || !display.view.attach(document)) {
        AERO_LOG_ERROR("hud", "assets/hud/hud_modern.rml could not be loaded; the race display is hidden\n");
        display.is_broken = true;
        return false;
    }
    display.context.open();
    display.context.set_captures_input(false);
    display.context.set_captures_mouse(false);
    display.context.close();
    return true;
}

hud::Options current_options() {
    return {.style = aero_setting_int(AERO_SETTING_HUD_STYLE),
            .speed_unit = aero_setting_int(AERO_SETTING_HUD_SPEED_UNIT),
            .scale = aero_setting(AERO_SETTING_HUD_SCALE) / 100.0f,
            .opacity = aero_setting(AERO_SETTING_HUD_OPACITY) / 100.0f,
            .shows_splits = aero_setting_int(AERO_SETTING_HUD_SHOW_SPLITS) != 0};
}

}

bool update_modern_hud(bool menu_open) {
    const int style = aero_setting_int(AERO_SETTING_HUD_STYLE);
    const bool is_drawn = style == HUD_STYLE_MODERN || style == HUD_STYLE_MINIMAL;
    if (!is_drawn || menu_open || !is_race_live()) {
        if (display.context != ContextId::null() && is_context_shown(display.context)) hide_context(display.context);
        return false;
    }
    if (display.context == ContextId::null() && !create_display()) return false;
    if (display.is_broken) return false;
    const auto now = Clock::now();
    const float seconds = std::chrono::duration<float>(now - display.last_update).count();
    display.last_update = now;
    aero_hud_latest_map(&display.map);
    display.view.update(display.frame, display.map, current_options(), seconds);
    if (!is_context_shown(display.context)) show_context(display.context, "");
    return true;
}

void destroy_modern_hud() { display = {}; }

}

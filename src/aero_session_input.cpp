#include "aero_session_input.h"

#include <SDL.h>

#include <atomic>
#include <bit>
#include <cstdlib>
#include <vector>

#include "aero_action_script.h"
#include "aero_guest_globals.h"
#include "aero_race_layout.h"
#include "aero_car_layout.h"
#include "aero_camera_effects.h"
#include "aero_driving_assists.h"
#include "aero_log.h"
#include "aero_race_options.h"
#include "aero_settings.h"
#include "recompinput/recompinput.h"
#include "recompinput/profiles.h"

extern "C" uint32_t aero_ws_get_output_aspect_bits(void);
extern "C" int aero_easy_turbo_enabled_for_player(int player);

namespace aero::session_input {
namespace {

std::vector<action_script::Event> script;
size_t next_event = 0;
std::atomic<uint8_t*> guest_memory{nullptr};
std::atomic_bool scripted_menu{false};

uint32_t word_at(gpr address) {
    uint8_t* rdram = guest_memory.load();
    return rdram == nullptr ? 0 : uint32_t(POINTEE_W(address));
}

uint32_t race_clock() { return word_at(RACE_STATE + RACE_CLOCK); }

uint32_t frozen_clock = 0;
int frozen_since = 0;
uint32_t clock_before_restart = 0;
bool restarting = false;

void report_freeze(int vi) {
    const uint32_t clock = race_clock();
    if (clock == frozen_clock) AERO_LOG_INFO("input", "race clock held at %u for %d VIs\n", clock, vi - frozen_since);
    else AERO_LOG_INFO("input", "race clock ran from %u to %u behind the menu\n", frozen_clock, clock);
}

void report_restart() {
    if (!restarting || race_clock() >= clock_before_restart || word_at(SCENE_PHASE) != PHASE_COUNTDOWN) return;
    restarting = false;
    const bool cleared = race_clock() < clock_before_restart && word_at(RACE_STATE + RACE_ELAPSED) == 0;
    AERO_LOG_INFO("input", "race restarted %s\n", cleared ? "with its clock at zero" : "without clearing its clock");
}

float checked_speed = 0.0f;

float craft_speed() { return std::bit_cast<float>(word_at(CARS + CAR_SPEED)); }

void report_speed(bool as_expected, const char* change) {
    AERO_LOG_INFO("input", "the craft %s%s from %.1f to %.1f\n", as_expected ? "" : "should have ", change,
                  double(checked_speed), double(craft_speed()));
}

void shorten_race_to_one_lap() {
    uint8_t* rdram = guest_memory.load();
    if (rdram != nullptr) MEM_B(RACE_LAPS, RACE_STATE) = 1;
}

void perform(action_script::Action action, int vi) {
    using action_script::Action;
    switch (action) {
        case Action::Restart: restarting = true; clock_before_restart = race_clock(); aero_race_request_restart(); break;
        case Action::MenuOpen: scripted_menu.store(true); aero_race_set_menu_open(1); break;
        case Action::CheckFreeze: frozen_clock = race_clock(); frozen_since = vi; break;
        case Action::MenuClose: report_freeze(vi); scripted_menu.store(false); aero_race_set_menu_open(0); break;
        case Action::LookBehind: aero_camera_set_look_behind(0, 1); break;
        case Action::LookAhead: aero_camera_set_look_behind(0, 0); break;
        case Action::CheckSpeed: checked_speed = craft_speed(); break;
        case Action::ExpectFaster: report_speed(craft_speed() > checked_speed, "sped up"); break;
        case Action::ExpectSlower: report_speed(craft_speed() < checked_speed, "slowed"); break;
        case Action::OneLap: shorten_race_to_one_lap(); break;
    }
}

bool restart_chord() {
    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    return keys != nullptr && keys[SDL_SCANCODE_R] && (keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL]);
}

}

void initialize() {
    const char* text = std::getenv("AERO_ACTION_SCRIPT");
    if (text == nullptr || text[0] == '\0') return;
    if (auto events = action_script::parse(text)) script = std::move(*events);
    else AERO_LOG_WARN("input", "AERO_ACTION_SCRIPT is not a list of vi:action entries; ignoring it\n");
}

void attach_memory(unsigned char* rdram) { guest_memory.store(rdram); }

void run_script(int vi) {
    for (; next_event < script.size() && script[next_event].vi <= vi; ++next_event) {
        perform(script[next_event].action, vi);
        AERO_LOG_INFO("input", "action script entry %zu at VI %d\n", next_event, vi);
    }
    report_restart();
}

void sample(bool menu_open) {
    using recompinput::GameInput;
    aero_race_set_menu_open(menu_open || scripted_menu.load());
    aero_camera_set_output_aspect(std::bit_cast<float>(aero_ws_get_output_aspect_bits()));

    recompinput::profiles::set_trigger_bindings_ignored(aero_setting_int(AERO_SETTING_ANALOG_TRIGGERS) != 0);

    aero_assists_set_easy_turbo(aero_easy_turbo_enabled_for_player(0));

    bool restart = false;
    for (int player = 0; player < 2; ++player) {
        const auto held = [&](GameInput input) {
            return !menu_open && recompinput::profiles::get_game_action(player, input);
        };
        if (script.empty()) aero_camera_set_look_behind(player, held(GameInput::GAME_ACTION_1));
        restart = restart || held(GameInput::GAME_ACTION_2);
        const auto trigger = [&](SDL_GameControllerAxis axis) {
            return menu_open ? 0.0f
                : recompinput::get_input_analog(player, recompinput::InputField::controller_analog(axis));
        };
        aero_assists_set_triggers(player, trigger(SDL_CONTROLLER_AXIS_TRIGGERRIGHT),
                                  trigger(SDL_CONTROLLER_AXIS_TRIGGERLEFT));
    }
    restart = restart || (!menu_open && restart_chord());
    static bool restart_was_held = false;
    if (restart && !restart_was_held) aero_race_request_restart();
    restart_was_held = restart;
}

}

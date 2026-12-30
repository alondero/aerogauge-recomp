#include "aero_config.h"
#include "aero_audio.h"
#include "aero_cheats.h"
#include "aero_region.h"
#include "aero_gyro_sdl.h"
#include "recompui/recompui.h"
#include "ui/aero_frontend_settings.h"
#include "recompui/config.h"
#include "recompinput/profiles.h"
#include "librecomp/game.hpp"
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <vector>

SDL_Window* window = nullptr;
void test_multiplayer_input(const std::filesystem::path& controls_path,
                            const std::function<void(bool&)>& with_assigned_pads);
int aero_japan = 0;
std::vector<recomp::GameEntry> supported_games;
namespace {
std::vector<std::function<void()>> pending;
int window_updates = 0;
void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
void flush() {
    auto actions = std::move(pending);
    pending.clear();
    for (auto& action : actions) action();
}

void set_environment(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value != nullptr ? value : "");
#else
    if (value != nullptr) setenv(name, value, 1);
    else unsetenv(name);
#endif
}

struct IsolatedConfig {
    std::filesystem::path root;
    std::string previous_root;
    bool had_previous_root = false;
    std::string previous_graphics_config;
    std::string previous_enhancements_config;
    std::string previous_debounce;
    std::string previous_force_full_lod;
    std::string previous_master_volume;
    bool had_previous_graphics_config = false;
    bool had_previous_enhancements_config = false;
    bool had_previous_debounce = false;
    bool had_previous_force_full_lod = false;
    bool had_previous_master_volume = false;

    IsolatedConfig() {
        const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
        root = std::filesystem::temp_directory_path() /
               ("aero-frontend-settings-test-" + std::to_string(unique));
#ifdef _WIN32
        if (const char* previous = std::getenv("LOCALAPPDATA")) {
            previous_root = previous;
            had_previous_root = true;
        }
        set_environment("LOCALAPPDATA", root.string().c_str());
#else
        if (const char* previous = std::getenv("XDG_CONFIG_HOME")) {
            previous_root = previous;
            had_previous_root = true;
        }
        set_environment("XDG_CONFIG_HOME", root.string().c_str());
#endif
        const auto pack = root / "AeroGaugeRecomp" / "music" / "test";
        std::filesystem::create_directories(pack);
        std::ofstream(pack / "music_pack.json")
            << R"({"schema":1,"id":"test.pack","name":"Test pack","tracks":{"RUSHING_WIND":"wind.wav"}})";
        if (const char* previous = std::getenv("AERO_GRAPHICS_CONFIG")) {
            previous_graphics_config = previous;
            had_previous_graphics_config = true;
        }
        if (const char* previous = std::getenv("AERO_ENHANCEMENTS_CONFIG")) {
            previous_enhancements_config = previous;
            had_previous_enhancements_config = true;
        }
        if (const char* previous = std::getenv("AERO_CONFIG_WRITE_DEBOUNCE_MS")) {
            previous_debounce = previous;
            had_previous_debounce = true;
        }
        if (const char* previous = std::getenv("AERO_FORCE_FULL_LOD")) {
            previous_force_full_lod = previous;
            had_previous_force_full_lod = true;
        }
        if (const char* previous = std::getenv("AERO_MASTER_VOLUME")) {
            previous_master_volume = previous;
            had_previous_master_volume = true;
        }
        set_environment("AERO_GRAPHICS_CONFIG", nullptr);
        set_environment("AERO_ENHANCEMENTS_CONFIG", nullptr);
        set_environment("AERO_FORCE_FULL_LOD", nullptr);
        set_environment("AERO_MASTER_VOLUME", nullptr);
        set_environment("AERO_CONFIG_WRITE_DEBOUNCE_MS", "60000");
    }

    ~IsolatedConfig() {
        std::error_code error;
        std::filesystem::remove_all(root, error);
#ifdef _WIN32
        set_environment("LOCALAPPDATA", had_previous_root ? previous_root.c_str() : nullptr);
#else
        set_environment("XDG_CONFIG_HOME", had_previous_root ? previous_root.c_str() : nullptr);
#endif
        set_environment("AERO_GRAPHICS_CONFIG",
                        had_previous_graphics_config ? previous_graphics_config.c_str() : nullptr);
        set_environment("AERO_ENHANCEMENTS_CONFIG",
                        had_previous_enhancements_config ? previous_enhancements_config.c_str() : nullptr);
        set_environment("AERO_CONFIG_WRITE_DEBOUNCE_MS",
                        had_previous_debounce ? previous_debounce.c_str() : nullptr);
        set_environment("AERO_FORCE_FULL_LOD",
                        had_previous_force_full_lod ? previous_force_full_lod.c_str() : nullptr);
        set_environment("AERO_MASTER_VOLUME",
                        had_previous_master_volume ? previous_master_volume.c_str() : nullptr);
    }
};

nlohmann::json read(const std::filesystem::path& path) {
    nlohmann::json value;
    std::ifstream(path) >> value;
    return value;
}
}
namespace aero::menu {
void enqueue(std::function<void()> action) { pending.push_back(std::move(action)); }
void apply_window_settings() { ++window_updates; }
bool captures_input() { return false; }
}

namespace {
void test_graphics_override(const std::filesystem::path& path, const std::string& name) {
    using namespace ultramodern::renderer;
    const bool car_detail = name == "AERO_FORCE_FULL_LOD";
    const nlohmann::json saved = {{"full_track", false}, {"draw_distance_scale", 40}, {"force_full_lod", false}};
    { std::ofstream file(path / "graphics.json"); file << saved; }
    set_environment(name.c_str(), "1");
    aero::config::load_and_apply_graphics();
    aero::menu::create_settings();
    recompui::config::finalize();
    flush();
    auto& graphics = recompui::config::get_config("graphics");
    for (const std::string id : {"track_visibility", "force_full_lod"}) {
        const bool locked = (id == "force_full_lod") == car_detail;
        require(graphics.is_config_option_disabled(graphics.get_config_schema().options_by_id.at(id)) == locked,
                "override locked the wrong graphics option");
        require((graphics.get_option(id).description.find(name) != std::string::npos) == locked,
                "help text must name the active override only on the option it locks");
    }
    const char* locked_id = car_detail ? "force_full_lod" : "track_visibility";
    const auto pinned = graphics.get_temp_option_value(locked_id);
    for (uint32_t quality : {0u, 2u}) {
        graphics.set_option_value("quality", quality);
        require(std::get<uint32_t>(graphics.get_temp_option_value("quality")) == quality,
                "an override must not stop a quality choice from matching");
        require(graphics.get_temp_option_value(locked_id) == pinned, "a quality choice staged an overridden option");
    }
    graphics.set_option_value("quality", 0u);
    graphics.save_config();
    flush();
    aero::config::flush_config_writes();
    const auto written = read(path / "graphics.json");
    require(written.at("res_option") == "Original", "quality Apply failed under an override");
    require(written.at("force_full_lod") == false, "the override leaked into saved car detail");
    require(written.at("full_track") == false, "the override leaked into saved full track");
    require(written.at("draw_distance_scale") == (car_detail ? 1 : 40),
            "the override changed the saved draw distance");
    set_environment(name.c_str(), nullptr);
}
}

void test_experience(const std::filesystem::path& path) {
    using aero::config::ExperiencePreset;
    auto& graphics = recompui::config::get_config("graphics");
    auto& camera = recompui::config::get_config("camera");
    aero::config::flush_config_writes();
    const auto before_graphics = read(path / "graphics.json");
    const auto before_enhancements = read(path / "enhancements.json");
    const auto choose = [&](ExperiencePreset preset) { graphics.set_option_value("experience", uint32_t(preset)); };
    const auto save = [&] {
        graphics.save_config();
        flush();
        aero::menu::refresh_settings();
        flush();
        aero::config::flush_config_writes();
    };
    const auto shown = [&] { return ExperiencePreset(std::get<uint32_t>(graphics.get_option_value("experience"))); };

    choose(ExperiencePreset::Authentic1997);
    save();
    require(aero::config::current_experience_preset() == ExperiencePreset::Authentic1997 &&
            shown() == ExperiencePreset::Authentic1997, "Authentic did not apply");
    const auto authentic_graphics = read(path / "graphics.json");
    const auto authentic_enhancements = read(path / "enhancements.json");

    choose(ExperiencePreset::Modern2026);
    require(graphics.is_dirty(), "a preset must wait for Apply");
    require(aero_setting_int(AERO_SETTING_CAMERA_DYNAMIC_FOV) == 0, "a staged preset reached the game early");
    graphics.revert_temp_config();
    flush();
    aero::config::flush_config_writes();
    require(read(path / "graphics.json") == authentic_graphics &&
            read(path / "enhancements.json") == authentic_enhancements, "discarding a preset changed saved settings");
    require(aero::config::current_experience_preset() == ExperiencePreset::Authentic1997,
            "discarding a preset changed live settings");

    choose(ExperiencePreset::Modern2026);
    save();
    require(aero::config::current_experience_preset() == ExperiencePreset::Modern2026 &&
            shown() == ExperiencePreset::Modern2026, "Modern did not apply");
    require(read(path / "enhancements.json").at("skip_qualifying") == "MidPack" &&
            std::get<bool>(camera.get_option_value("camera_dynamic_fov")),
            "a preset must reach the other settings pages");

    { std::ofstream file(path / "graphics.json"); file << before_graphics; }
    { std::ofstream file(path / "enhancements.json"); file << before_enhancements; }
    aero::config::load_and_apply_graphics();
    aero::menu::refresh_settings();
    flush();
}

int main(int argc, char** argv) {
    try {
        aero_japan = argc > 1 && std::string_view(argv[1]) == "jp";
        IsolatedConfig isolated;
        const auto path = aero::config::app_config_dir();
        std::filesystem::create_directories(path);
        recomp::register_config_path(path);
        { std::ofstream file(path / "cheats.json");
          file << R"({"infinite_damage":true,"always_first_position":true})"; }
        if (argc > 1 && std::string_view(argv[1]).starts_with("AERO_")) {
            test_graphics_override(path, argv[1]);
            return 0;
        }
        const nlohmann::json initial = {
            {"ds_option", 3}, {"msaa_option", "MSAA8X"},
            {"window_width", 1920}, {"window_height", 1080},
            {"texture_pack", "seed-pack"}, {"texture_dump", "seed-dump"},
            {"future_option", "preserve me"}, {"full_track", true},
            {"draw_distance_scale", 0}};
        { std::ofstream file(path / "graphics.json"); file << initial; }
        { std::ofstream file(path / "enhancements.json"); file << R"({"easy_turbo_boost":false})"; }
        aero::config::load_and_apply_graphics();
        aero::menu::create_settings();
        require(recompui::get_game_mod_id() == (aero_japan ? "aerogauge.jp.rev_a" : "aerogauge"),
                "initial Mods settings must use the selected ROM region");
        bool controls_tab_registered = true;
        try {
            recompui::config::set_tab_visible("controls", true);
        } catch (const std::exception&) {
            controls_tab_registered = false;
        }
        require(controls_tab_registered, "controls tab not registered");
        recompui::config::finalize();
        flush();
        auto& graphics = recompui::config::get_config("graphics");
        auto& cheats = recompui::config::get_config("gameplay");
        require(cheats.external_storage && !cheats.requires_confirmation,
                "cheats must be immediate and session-only");
        std::filesystem::remove(path / "cheats.json");
        for (const auto& entry : aero::cheats::catalog) {
            require(!aero::cheats::enabled(entry.cheat) &&
                    !std::get<bool>(cheats.get_option_value(entry.id)),
                    "cheat was restored on startup");
            cheats.set_option_value(entry.id, true);
            require(aero::cheats::enabled(entry.cheat), "cheat did not enable immediately");
            require(!cheats.is_dirty(), "cheat requires Apply");
            cheats.set_option_value(entry.id, false);
            require(!aero::cheats::enabled(entry.cheat), "cheat did not disable immediately");
            aero::cheats::set_enabled(entry.cheat, true);
            aero::menu::refresh_settings();
            require(std::get<bool>(cheats.get_option_value(entry.id)), "cheat refresh lost live flag");
            cheats.set_option_value(entry.id, false);
        }
        require(!std::filesystem::exists(path / "cheats.json"), "cheats unexpectedly persisted");
        auto& rumble = recompui::config::get_config("rumble_motion");
        const auto env_off = [](const char* name) {
            const char* value = std::getenv(name);
            return value && std::string_view(value) == "0";
        };
        for (const auto* player : {"player1_", "player2_"}) {
            for (const auto* field : {"strength", "collision_strength", "turbo_strength"}) {
                const auto key = std::string(player) + field;
                const bool muted = env_off("AERO_RUMBLE") ||
                    (std::string_view(field).starts_with("turbo") && env_off("AERO_RUMBLE_TURBO"));
                require(rumble.is_config_option_disabled(rumble.get_config_schema().options_by_id.at(key)) == muted,
                        "rumble override disabled the wrong menu controls");
            }
        }
        const auto rumble_hidden = [&](const char* id) {
            return rumble.is_config_option_hidden(rumble.get_config_schema().options_by_id.at(id));
        };
        for (const char* id : {"player1_strength", "player1_tilt", "player2_strength", "player2_tilt", "show_advanced"})
            require(!rumble_hidden(id), "everyday rumble and motion setting hidden");
        for (const char* id : {"player1_collision_strength", "player2_turbo_strength", "player1_dead_zone",
                               "player1_recenter", "player2_sensitivity"})
            require(rumble_hidden(id), "advanced or inactive setting shown by default");
        rumble.set_option_value("show_advanced", true);
        require(!rumble_hidden("player1_collision_strength") && !rumble_hidden("player2_turbo_strength"),
                "advanced rumble settings not revealed");
        require(rumble_hidden("player1_dead_zone"), "dead zone shown while tilt steering is off");
        rumble.set_option_value("show_advanced", false);
        require(rumble_hidden("player1_collision_strength"), "advanced rumble settings not collapsed");
        require(pending.empty(), "advanced disclosure queued a settings write");
        require(aero::config::rumble_settings(0) == aero::haptics::Settings{} &&
                aero::config::rumble_settings(1) == aero::haptics::Settings{},
                "old enhancement files must keep existing rumble defaults for both players");
        rumble.set_option_value("player1_strength", 0.0);
        rumble.set_option_value("player1_collision_strength", 25.0);
        rumble.set_option_value("player1_collision_strength", 0.0);
        rumble.set_option_value("player2_strength", 50.0);
        rumble.set_option_value("player2_turbo_strength", 75.0);
        rumble.set_option_value("player2_turbo_strength", 0.0);
        require(aero::config::rumble_settings(0).strength == 100,
                "rumble changes escaped the SDL action queue");
        flush();
        const aero::haptics::Settings p1_rumble{.strength = 0, .collision_enabled = false, .collision_strength = 25};
        const aero::haptics::Settings p2_rumble{.strength = 50, .turbo_enabled = false, .turbo_strength = 75};
        require(aero::config::rumble_settings(0) == p1_rumble &&
                aero::config::rumble_settings(1) == p2_rumble,
                "queued rumble fields clobbered one another or the other player");
        aero::config::flush_config_writes();
        auto saved_rumble = read(path / "enhancements.json");
        require(saved_rumble.at("rumble_player1").at("strength") == 0 &&
                saved_rumble.at("rumble_player2").at("turbo_strength") == 75,
                "rumble settings did not persist");
        aero::config::load_and_apply_graphics();
        require(aero::config::rumble_settings(0) == p1_rumble &&
                aero::config::rumble_settings(1) == p2_rumble, "rumble reload lost player settings");
        aero::config::set_rumble_settings(0, {.strength = 100});
        aero::menu::refresh_settings();
        flush();
        require(std::get<double>(rumble.get_option_value("player1_strength")) == 100.0 &&
                std::get<double>(rumble.get_option_value("player2_strength")) == 50.0,
                "rumble refresh mixed player settings");
        require(std::get<double>(rumble.get_option_value("player2_turbo_strength")) == 0.0,
                "a disabled rumble event must read as 0%");
        rumble.set_option_value("player2_turbo_strength", 40.0);
        flush();
        require(aero::config::rumble_settings(1).turbo_enabled && aero::config::rumble_settings(1).turbo_strength == 40,
                "raising an event slider must turn the event back on");
        auto& audio = recompui::config::get_config("audio");
        require(audio.external_storage && !audio.requires_confirmation,
                "audio settings must be immediate and port-owned");
        require(std::get<double>(audio.get_option_value("master_volume")) == 100.0 &&
                !std::get<bool>(audio.get_option_value("master_muted")),
                "audio page must show the persisted defaults");
        audio.set_option_value("master_volume", 35.0);
        require(aero::config::master_volume() == 100,
                "audio changes escaped the SDL action queue");
        flush();
        require(aero::config::master_volume() == 35, "the queued master volume did not apply");
        require(aero::audio::master_gain() == 0.35f,
                "the audio path did not receive the master volume");
        audio.set_option_value("master_muted", true);
        flush();
        require(aero::config::master_muted() && aero::audio::master_gain() == 0.0f,
                "the mute toggle did not silence the audio path");
        require(audio.is_config_option_disabled(audio.get_config_schema().options_by_id.at("master_volume")),
                "the volume slider must be disabled while muted");
        audio.set_option_value("master_muted", false);
        flush();
        require(!aero::config::master_muted() && aero::audio::master_gain() == 0.35f,
                "unmuting must restore the saved level");
        require(!audio.is_config_option_disabled(audio.get_config_schema().options_by_id.at("master_volume")),
                "the volume slider must come back when unmuted");
        aero::config::flush_config_writes();
        const auto saved_audio = read(path / "enhancements.json");
        require(saved_audio.at("master_volume") == 35 && saved_audio.at("master_muted") == false,
                "the master volume did not persist");
        aero::config::load_and_apply_graphics();
        require(aero::config::master_volume() == 35 && !aero::config::master_muted(),
                "the master volume did not survive a reload");
        require(aero::audio::master_gain() == 0.35f,
                "the reload did not publish the persisted gain");
        aero::menu::refresh_settings();
        flush();
        require(std::get<double>(audio.get_option_value("master_volume")) == 35.0,
                "the audio page did not show the persisted level");
        const char* const mixers[] = {"volume_music", "volume_sfx", "volume_engine", "volume_announcer"};
        require(audio.get_config_schema().options_by_id.contains("music_pack") &&
                std::get<uint32_t>(audio.get_option_value("music_pack")) == 0,
                "the original soundtrack must be the default");
        for (int i = 0; i < 4; ++i) audio.set_option_value(mixers[i], 80.0 - i * 10.0);
        audio.set_option_value("music_pack", 1u);
        flush();
        aero::config::flush_config_writes();
        const auto saved_mix = read(path / "enhancements.json");
        for (int i = 0; i < 4; ++i)
            require(saved_mix.at(mixers[i]) == 80 - i * 10, "a mixer slider did not persist");
        require(saved_mix.at("music_pack") == "test.pack", "the selected music pack did not persist");
        audio.set_option_value("music_pack", 0u);
        for (const char* mixer : mixers) audio.set_option_value(mixer, 100.0);
        flush();
        require(aero::config::music_pack().empty(), "the original soundtrack could not be restored");
        aero::config::flush_config_writes();
        { std::ofstream file(path / "enhancements.json"); file << saved_mix; }
        aero::config::load_and_apply_graphics();
        aero::menu::refresh_settings();
        flush();
        for (int i = 0; i < 4; ++i)
            require(std::get<double>(audio.get_option_value(mixers[i])) == 80.0 - i * 10.0,
                    "a mixer slider did not survive a reload");
        require(std::get<uint32_t>(audio.get_option_value("music_pack")) == 1,
                "the selected music pack did not survive a reload");
        auto hand_edit = read(path / "graphics.json");
        hand_edit["future_option"] = "preserve me";
        { std::ofstream file(path / "graphics.json"); file << hand_edit; }
        auto& motion = rumble;
        require(!aero::config::gyro_settings(0).enabled && !aero::config::gyro_settings(1).enabled,
                "both players' gyro steering must default off");
        aero::gyro::update();
        require(!aero::gyro::available(0) && !aero::gyro::available(1), "sensorless host must report motion unavailable");
        for (const char* id : {"player1_tilt", "player2_tilt", "player1_recenter", "player2_recenter"}) {
            const auto index = motion.get_config_schema().options_by_id.at(id);
            require(motion.is_config_option_disabled(index), "unavailable motion controls must be disabled");
        }
        motion.update_option_value("player1_sensitivity", 2.0);
        motion.update_option_value("player1_dead_zone", 3.0);
        require(aero::config::gyro_settings(0).sensitivity == 1, "motion settings escaped the main-thread queue");
        flush();
        require(aero::config::gyro_settings(0).sensitivity == 2 && aero::config::gyro_settings(0).dead_zone == 3,
                "queued motion edits must merge");
        require(aero::config::gyro_settings(1).sensitivity == 1, "motion preferences crossed player slots");
        aero::config::set_gyro_settings(1, {true, 1.5f, 1});
        aero::menu::refresh_motion_settings();
        require(!motion.is_config_option_disabled(motion.get_config_schema().options_by_id.at("player2_tilt")),
                "an unavailable enabled sensor must still be switchable off");
        require(!rumble_hidden("player2_recenter") && !rumble_hidden("player2_sensitivity") &&
                rumble_hidden("player1_recenter"), "tilt options must follow each player's tilt switch");
        motion.update_option_value("player2_tilt", false);
        motion.update_option_value("player1_recenter", uint32_t(0));
        flush();
        require(std::get<uint32_t>(motion.get_option_value("player1_recenter")) != 0, "calibration action must reset after selection");
        require(aero::gyro::steering(0) == 0 && aero::gyro::steering(1) == 0, "unavailable sensors must never steer");
        aero::config::flush_config_writes();
        auto saved_motion = read(path / "enhancements.json");
        require(saved_motion.at("gyro_player1").at("sensitivity") == 2 &&
                saved_motion.at("gyro_player2").at("enabled") == false, "per-player gyro persistence failed");
        require(!aero::config::easy_turbo_boost() && !aero::config::easy_turbo_boost_player2(),
                "motion edits enabled Easy Turbo");
        require(!aero::config::force_full_lod(), "full LOD must default off");
        graphics.set_option_value("force_full_lod", true);
        flush();
        require(!aero::config::force_full_lod(), "LOD applied before Apply");
        graphics.revert_temp_config();
        require(!std::get<bool>(graphics.get_temp_option_value("force_full_lod")), "LOD discard failed");
        graphics.set_option_value("force_full_lod", true);
        graphics.save_config();
        require(!aero::config::force_full_lod(), "LOD save escaped main-thread queue");
        flush();
        require(aero::config::force_full_lod(), "LOD Apply failed");
        aero::config::flush_config_writes();
        require(read(path / "graphics.json").at("force_full_lod") == true, "LOD persistence");
        set_environment("AERO_FORCE_FULL_LOD", "0");
        require(!aero::config::force_full_lod(), "LOD environment override");
        set_environment("AERO_FORCE_FULL_LOD", nullptr);
        const uint64_t writes_before_noop_apply = aero::config::config_write_count();
        graphics.save_config();
        flush();
        aero::config::flush_config_writes();
        require(aero::config::config_write_count() == writes_before_noop_apply,
                "unchanged Graphics Apply does not dirty graphics.json");
        using namespace ultramodern::renderer;
        const int keyboard_profile = recompinput::profiles::get_sp_keyboard_profile_index();
        const int controller_profile = recompinput::profiles::get_sp_controller_profile_index();
        require(recompinput::profiles::get_input_binding(
                    keyboard_profile, recompinput::GameInput::A, 0) ==
                    recompinput::InputField::keyboard(SDL_SCANCODE_X),
                "keyboard defaults not configured");
        require(recompinput::profiles::get_input_binding(
                    controller_profile, recompinput::GameInput::A, 0) ==
                    recompinput::InputField::controller_digital(SDL_CONTROLLER_BUTTON_A),
                "controller defaults not configured");
        const auto keyboard_a = recompinput::profiles::get_input_binding(
            keyboard_profile, recompinput::GameInput::A, 0);
        recompinput::profiles::set_input_binding(
            keyboard_profile, recompinput::GameInput::A, 0, recompinput::InputField::keyboard(SDL_SCANCODE_Z));
        require(recompinput::profiles::get_input_binding(
                    keyboard_profile, recompinput::GameInput::A, 0) ==
                    recompinput::InputField::keyboard(SDL_SCANCODE_Z),
                "synchronized binding update not visible");
        recompinput::profiles::set_input_binding(
            keyboard_profile, recompinput::GameInput::A, 0, keyboard_a);
        require(recompinput::get_game_input_description(recompinput::GameInput::A) ==
                    "Accelerates during a race and confirms menu choices.",
                "control descriptions not configured");
        require(recompinput::profiles::save_controls_config(path / "controls.json"),
                "controls persistence failed");
        require(std::filesystem::exists(path / "controls.json"),
                "controls file not created");
        require(!recompinput::players::is_single_player_mode() &&
                    recompinput::players::get_max_number_of_players() == 2,
                "two-player assignment not configured");
        test_multiplayer_input(path / "controls.json", [&](bool& motion_sensors) {
            const auto disabled = [&](const char* id) {
                return motion.is_config_option_disabled(motion.get_config_schema().options_by_id.at(id));
            };
            motion_sensors = true;
            aero::gyro::update();
            aero::menu::refresh_motion_settings();
            require(aero::gyro::available(0) && !disabled("player1_tilt") && disabled("player1_recenter"),
                    "an available sensor must offer tilt steering first");
            motion.set_option_value("player1_tilt", true);
            flush();
            require(!rumble_hidden("player1_recenter") && !disabled("player1_recenter"),
                    "turning tilt steering on must reveal a usable Set centre");
            motion.set_option_value("player1_tilt", false);
            flush();
            require(rumble_hidden("player1_recenter") && disabled("player1_recenter"),
                    "turning tilt steering off must retire Set centre");
            motion_sensors = false;
            aero::gyro::update();
            aero::menu::refresh_motion_settings();
        });
        require(std::get<uint32_t>(graphics.get_option_value("ds_option")) == 3, "supersampling import");
        require(std::get<uint32_t>(graphics.get_option_value("msaa_option")) == uint32_t(Antialiasing::MSAA8X), "MSAA import");
        for (const char* key : {"api_option", "hpfb_option",
                               "texture_dump", "window_size", "force_full_lod",
                               "quality", "track_visibility", "developer_mode"}) {
            require(graphics.has_option(key), "missing graphics option");
        }
        require(!graphics.has_option("texture_pack"), "texture packs must be managed in Mods");
        const auto hidden = [&](const char* id) {
            return graphics.is_config_option_hidden(graphics.get_config_schema().options_by_id.at(id));
        };
        const char* advanced_ids[] = {"res_option", "msaa_option", "hpfb_option", "force_full_lod", "hr_option",
                                      "api_option", "developer_mode", "texture_dump"};
        for (const char* id : {"wm_option", "window_size", "ar_option", "rr_option", "quality",
                               "track_visibility", "show_advanced"})
            require(!hidden(id), "everyday graphics setting hidden");
        for (const char* id : advanced_ids) require(hidden(id), "advanced graphics setting shown by default");
        require(hidden("rr_manual_value") && hidden("ds_option"), "inapplicable graphics setting shown");
        graphics.set_option_value("show_advanced", true);
        for (const char* id : advanced_ids) require(!hidden(id), "advanced graphics setting not revealed");
        require(hidden("ds_option"), "supersampling shown while it has no effect");
        graphics.set_option_value("res_option", uint32_t(Resolution::Original));
        require(!hidden("ds_option"), "supersampling hidden while it applies");
        graphics.set_option_value("rr_option", uint32_t(RefreshRate::Manual));
        graphics.set_option_value("wm_option", uint32_t(WindowMode::Fullscreen));
        require(!hidden("rr_manual_value") && hidden("window_size"), "dependent settings did not follow their switch");
        graphics.revert_temp_config();
        require(hidden("ds_option") && hidden("rr_manual_value") && !hidden("window_size"),
                "discard left the wrong settings visible");
        require(!hidden("res_option"), "discard collapsed the advanced settings");
        graphics.set_option_value("show_advanced", false);
        require(!graphics.is_dirty() && pending.empty(), "advanced disclosure asked for Apply");
        require(std::get<uint32_t>(graphics.get_option_value("window_size")) == 3,
                "window size preset not derived from graphics.json");
        require(std::get<uint32_t>(graphics.get_option_value("track_visibility")) == 2,
                "unlimited distance with full geometry must read as Whole circuit");
        require(std::get<uint32_t>(graphics.get_option_value("quality")) == 3,
                "hand-picked graphics must read as Custom quality");
        for (const auto& [full_track, distance, expected] :
             {std::tuple{false, 1.0f, 0u}, std::tuple{false, 100.0f, 1u}, std::tuple{false, 0.0f, 1u},
              std::tuple{true, 100.0f, 2u}, std::tuple{true, 0.0f, 2u}, std::tuple{true, 1.0f, 3u},
              std::tuple{false, 40.0f, 3u}}) {
            aero::config::set_full_track(full_track);
            aero::config::set_draw_distance_scale(distance);
            aero::menu::refresh_settings();
            require(std::get<uint32_t>(graphics.get_option_value("track_visibility")) == expected,
                    "track visibility misread the saved pair");
        }
        graphics.set_option_value("ar_option", uint32_t(AspectRatio::Original));
        graphics.save_config();
        flush();
        require(!aero::config::full_track() && aero::config::draw_distance_scale() == 40.0f,
                "an unrelated Apply rewrote a custom draw distance");
        for (const auto& [choice, full_track, distance] :
             {std::tuple{0u, false, 1.0f}, std::tuple{1u, false, 100.0f}, std::tuple{2u, true, 100.0f}}) {
            const bool before_track = aero::config::full_track();
            const float before_distance = aero::config::draw_distance_scale();
            graphics.set_option_value("track_visibility", choice);
            flush();
            require(aero::config::full_track() == before_track &&
                    aero::config::draw_distance_scale() == before_distance, "track visibility applied before Apply");
            graphics.save_config();
            flush();
            require(aero::config::full_track() == full_track &&
                    aero::config::draw_distance_scale() == distance, "track visibility Apply failed");
        }
        graphics.set_option_value("ds_option", uint32_t(4));
        require(aero::config::current_graphics().ds_option == 3 && pending.empty(), "unapplied edit escaped");
        graphics.revert_temp_config();
        require(std::get<uint32_t>(graphics.get_temp_option_value("ds_option")) == 3, "discard failed");
        graphics.set_option_value("ds_option", uint32_t(4));
        aero::config::update_saved_window_mode(WindowMode::Fullscreen);
        aero::menu::refresh_settings();
        require(std::get<uint32_t>(graphics.get_temp_option_value("ds_option")) == 4, "refresh discarded dirty edit");
        graphics.save_config();
        require(aero::config::current_graphics().ds_option == 3, "render-thread save was not deferred");
        flush();
        require(aero::config::current_graphics().ds_option == 4, "apply failed");
        require(aero::config::current_graphics().wm_option == WindowMode::Fullscreen, "apply undid F11");
        require(window_updates == 0, "unrelated apply changed window");
        graphics.set_option_value("window_size", uint32_t(4));
        flush();
        require(pending.empty(), "unapplied window preset leaked into main-thread queue");
        require(aero::config::window_size().width != 2560, "unapplied window preset leaked");
        graphics.revert_temp_config();

        aero::config::set_window_size({1920, 1000});
        graphics.set_option_value("window_size", uint32_t(11));
        graphics.save_config();
        flush();
        require(aero::config::window_size().width == 1920 && aero::config::window_size().height == 1000,
                "custom resolution destroyed on apply");

        graphics.set_option_value("window_size", uint32_t(4));
        graphics.save_config();
        flush();
        require(aero::config::window_size().width == 2560 && aero::config::window_size().height == 1440,
                "window preset apply");
        require(window_updates >= 1, "window preset did not resize window");
        const int updates_before = window_updates;
        graphics.set_option_value("texture_dump", std::string("new-dump"));
        graphics.set_option_value("api_option", uint32_t(GraphicsApi::Vulkan));
        graphics.save_config();
        flush();
        require(window_updates == updates_before, "unrelated apply re-resized window");
        require(aero::config::window_size().width == 2560, "apply lost the picked window size");
        require(aero::config::texture_pack_path() == "seed-pack", "Graphics changed the legacy pack");
        auto& gameplay = recompui::config::get_config("gameplay");
        gameplay.set_option_value("easy_turbo", true);
        gameplay.set_option_value("easy_turbo_player2", true);
        gameplay.set_option_value("simulation_rate", uint32_t(60));
        require(!aero::config::easy_turbo_boost(), "assist escaped main-thread queue");
        flush();
        require(aero::config::easy_turbo_boost(), "easy turbo update");
        require(aero::config::easy_turbo_boost_player2(), "P2 easy turbo update");
        require(aero::config::simulation_rate() == 60, "simulation rate update");
        aero::config::set_easy_turbo_boost_player2(false);
        require(aero::config::easy_turbo_boost() && !aero::config::easy_turbo_boost_player2(),
                "player assists must be independent");
        aero::config::set_easy_turbo_boost_player2(true);
        aero::config::flush_config_writes();
        const auto saved = read(path / "graphics.json");
        require(saved.at("future_option") == "preserve me", "unknown config key lost");
        require(saved.at("ds_option") == 4 && saved.at("api_option") == "Vulkan", "graphics persistence");
        require(saved.at("full_track") == true && saved.at("draw_distance_scale") == 100, "track visibility persistence");
        require(saved.at("texture_dump") == "new-dump", "texture dump persistence");
        require(saved.at("texture_pack") == "seed-pack", "Graphics lost the legacy pack key");
        require(read(path / "enhancements.json").at("easy_turbo_boost") == true, "enhancement persistence");
        require(read(path / "enhancements.json").at("easy_turbo_boost_player2") == true, "P2 enhancement persistence");
        require(read(path / "enhancements.json").at("simulation_rate") == 60, "simulation rate persistence");
        aero::config::set_easy_turbo_boost(false);
        aero::menu::refresh_settings();
        require(!std::get<bool>(gameplay.get_option_value("easy_turbo")), "easy turbo refresh");
        graphics.set_option_value("developer_mode", true);
        require(!aero::config::current_graphics().developer_mode, "developer overlay applied before Apply");
        graphics.save_config();
        flush();
        require(aero::config::current_graphics().developer_mode, "developer overlay apply");
        const auto before_preset = aero::config::current_graphics();
        const auto size_before_preset = aero::config::window_size();
        const auto pack_before_preset = aero::config::texture_pack_path();
        graphics.clear_config_option_updates();
        graphics.set_option_value("quality", uint32_t(0));
        require(aero::config::current_graphics() == before_preset && pending.empty(),
                "preset escaped the confirmation transaction");
        require(std::get<uint32_t>(graphics.get_temp_option_value("res_option")) == uint32_t(Resolution::Original),
                "preset did not stage native resolution");
        for (const char* key : {"res_option", "ds_option", "msaa_option", "rr_option", "hpfb_option"}) {
            const auto index = graphics.get_config_schema().options_by_id.at(key);
            bool notified = false;
            for (const auto& update : graphics.get_config_option_updates()) {
                if (update.option_index != index) continue;
                for (auto type : update.updates)
                    notified |= type == recomp::config::ConfigOptionUpdateType::Value;
            }
            require(notified, "preset did not notify the individual UI control");
        }
        graphics.set_option_value("msaa_option", uint32_t(Antialiasing::MSAA8X));
        graphics.set_option_value("quality", uint32_t(0));
        require(std::get<uint32_t>(graphics.get_temp_option_value("msaa_option")) == uint32_t(Antialiasing::None),
                "same preset cannot be reapplied after an individual edit");
        graphics.revert_temp_config();
        for (const char* key : {"res_option", "ds_option", "msaa_option", "rr_option", "hpfb_option"})
            require(graphics.get_temp_option_value(key) == graphics.get_option_value(key),
                    "preset discard lost custom settings");
        require(!graphics.is_dirty(), "preset discard left dirty options");
        graphics.set_option_value("quality", uint32_t(0));
        graphics.save_config();
        require(aero::config::current_graphics() == before_preset, "preset Apply escaped main-thread queue");
        flush();
        const auto low_power = aero::config::current_graphics();
        require(low_power.res_option == Resolution::Original && low_power.ds_option == 1 &&
                low_power.msaa_option == Antialiasing::None && low_power.rr_option == RefreshRate::Original &&
                low_power.hpfb_option == HighPrecisionFramebuffer::Off, "low-power Apply failed");
        require(low_power.api_option == before_preset.api_option && low_power.wm_option == before_preset.wm_option &&
                low_power.ar_option == before_preset.ar_option && low_power.hr_option == before_preset.hr_option &&
                low_power.developer_mode == before_preset.developer_mode &&
                aero::config::texture_pack_path() == pack_before_preset &&
                aero::config::window_size().width == size_before_preset.width &&
                aero::config::window_size().height == size_before_preset.height, "preset overwrote unrelated settings");
        require(!aero::config::full_track() && aero::config::draw_distance_scale() == 1.0f &&
                !aero::config::force_full_lod(), "low quality must also restore the original track visibility");
        aero::config::flush_config_writes();
        auto saved_preset = read(path / "graphics.json");
        require(saved_preset.at("res_option") == "Original" && saved_preset.at("msaa_option") == "None" &&
                saved_preset.at("rr_option") == "Original" && saved_preset.at("hpfb_option") == "Off" &&
                saved_preset.at("ds_option") == 1, "preset persistence failed");
        require(saved_preset.at("future_option") == "preserve me", "preset lost unrelated JSON keys");
        graphics.set_option_value("quality", uint32_t(1));
        graphics.save_config();
        flush();
        const auto defaults = aero::config::default_graphics_config();
        const auto restored = aero::config::current_graphics();
        require(restored.res_option == defaults.res_option && restored.ds_option == defaults.ds_option &&
                restored.msaa_option == defaults.msaa_option && restored.rr_option == defaults.rr_option &&
                restored.hpfb_option == defaults.hpfb_option, "default rendering preset failed");
        require(aero::config::full_track() && aero::config::draw_distance_scale() == 100.0f,
                "standard quality must restore the whole circuit");
        graphics.set_option_value("msaa_option", uint32_t(Antialiasing::MSAA8X));
        require(std::get<uint32_t>(graphics.get_temp_option_value("quality")) == 3, "an edit must read as Custom quality");
        graphics.set_option_value("msaa_option", uint32_t(defaults.msaa_option));
        require(std::get<uint32_t>(graphics.get_temp_option_value("quality")) == 1 && !graphics.is_dirty(),
                "undoing an edit must return to the matching quality");
        graphics.set_option_value("msaa_option", uint32_t(Antialiasing::MSAA8X));
        require(std::get<uint32_t>(graphics.get_option_value("quality")) == 1,
                "an unapplied edit committed the derived quality");
        graphics.revert_temp_config();
        require(std::get<uint32_t>(graphics.get_temp_option_value("quality")) == 1 && !graphics.is_dirty(),
                "discard left the derived quality at Custom");
        graphics.set_option_value("rr_option", uint32_t(RefreshRate::Original));
        graphics.save_config();
        flush();
        graphics.set_option_value("msaa_option", uint32_t(Antialiasing::MSAA8X));
        graphics.revert_temp_config();
        require(std::get<uint32_t>(graphics.get_temp_option_value("rr_option")) == uint32_t(RefreshRate::Original) &&
                !graphics.is_dirty(), "discarding back to a quality restaged its frame rate");
        graphics.set_option_value("rr_option", uint32_t(RefreshRate::Manual));
        graphics.set_option_value("quality", uint32_t(2));
        require(std::get<uint32_t>(graphics.get_temp_option_value("msaa_option")) == uint32_t(Antialiasing::MSAA4X) &&
                std::get<bool>(graphics.get_temp_option_value("force_full_lod")) &&
                std::get<uint32_t>(graphics.get_temp_option_value("rr_option")) == uint32_t(RefreshRate::Manual),
                "high quality staging failed or replaced a chosen frame rate");
        graphics.revert_temp_config();
        require(std::get<uint32_t>(graphics.get_temp_option_value("quality")) == 1 && !graphics.is_dirty(),
                "quality discard failed");
        graphics.update_option_disabled("msaa_option", true);
        graphics.set_option_value("quality", uint32_t(0));
        graphics.set_option_value("quality", uint32_t(1));
        require(std::get<uint32_t>(graphics.get_temp_option_value("msaa_option")) == uint32_t(Antialiasing::None),
                "preset bypassed disabled MSAA control");
        graphics.revert_temp_config();
        require(!graphics.is_dirty() && graphics.get_temp_option_value("msaa_option") ==
                graphics.get_option_value("msaa_option"), "disabled-MSAA preset discard failed");
        graphics.update_option_disabled("msaa_option", false);
        graphics.update_enum_option_disabled("msaa_option", uint32_t(Antialiasing::MSAA2X), true);
        graphics.set_option_value("quality", uint32_t(0));
        graphics.set_option_value("quality", uint32_t(1));
        require(std::get<uint32_t>(graphics.get_temp_option_value("msaa_option")) == uint32_t(Antialiasing::None),
                "preset bypassed disabled MSAA sample count");
        graphics.revert_temp_config();
        graphics.update_enum_option_disabled("msaa_option", uint32_t(Antialiasing::MSAA2X), false);
        aero::config::flush_config_writes();
        aero::config::load_and_apply_graphics();
        require(aero::config::gyro_settings(0).sensitivity == 2 && aero::config::gyro_settings(1).dead_zone == 1,
                "motion preferences did not reload or were lost by assist edits");
        test_experience(path);
        aero::config::flush_config_writes();
        { std::ofstream file(path / "enhancements.json"); file << R"({
            "rumble_player1":{"strength":-5,"collision_enabled":"bad","collision_strength":500},
            "rumble_player2":{"strength":"bad","turbo_enabled":false,"turbo_strength":12.5}
        })"; }
        aero::config::load_and_apply_graphics();
        require(aero::config::rumble_settings(0) == aero::haptics::Settings{.strength = 0} &&
                aero::config::rumble_settings(1) == aero::haptics::Settings{.turbo_enabled = false},
                "partial or invalid rumble settings did not default/clamp independently");
        aero::config::set_rumble_settings(1, {.strength = 999, .collision_strength = -5, .turbo_strength = 999});
        require(aero::config::rumble_settings(1) ==
                aero::haptics::Settings{.collision_strength = 0}, "rumble setter did not clamp");
        aero::config::set_easy_turbo_boost(true);
        aero::config::flush_config_writes();
        require(read(path / "enhancements.json").at("rumble_player1").at("strength") == 0 &&
                read(path / "enhancements.json").at("rumble_player2").at("collision_strength") == 0,
                "assist write lost rumble settings");
        { std::ofstream file(path / "enhancements.json"); file << "{broken"; }
        aero::config::load_and_apply_graphics();
        require(aero::config::rumble_settings(0) == aero::haptics::Settings{} &&
                aero::config::rumble_settings(1) == aero::haptics::Settings{},
                "malformed file retained stale rumble settings");
        { std::ifstream file(path / "enhancements.json"); std::string text;
          std::getline(file, text); require(text == "{broken", "malformed enhancements file was replaced"); }
        aero::config::flush_config_writes();
        std::cout << "Frontend settings integration passed\n";
        require(!std::filesystem::exists(path / "cheats.json"), "later settings writes persisted cheats");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

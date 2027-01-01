#include "aero_frontend_settings.h"
#include "aero_setting_controls.h"
#include "aero_config.h"
#include "aero_cheats.h"
#include "aero_menu.h"
#include "aero_mods.h"
#include "aero_music_player.h"
#include "aero_region.h"
#include "aero_gyro_sdl.h"
#include "aero_texture_pack_ui.h"
#include "composites/ui_mod_menu.h"
#include "recompui/recompui.h"
#include "recompui/config.h"
#include "recompinput/input_mapping.h"
#include "recompinput/players.h"
#include "recompinput/input_types.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <array>
#include <functional>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

namespace aero::menu {
namespace {
using recomp::config::Config;
using recomp::config::ConfigValueVariant;
using recomp::config::OptionChangeContext;
using namespace ultramodern::renderer;
using aero::config::ExperiencePreset;
using aero::config::ExperienceState;
GraphicsConfig seeded;
std::string seeded_dump;
uint32_t seeded_track = 0;
bool rumble_motion_created = false;
bool updating_graphics = false;
std::optional<ExperiencePreset> experience_base;

struct WindowPreset { uint32_t value; int width; int height; };
constexpr WindowPreset kWindowPresets[] = {
    {0, 640, 360}, {1, 1280, 720}, {2, 1600, 900}, {3, 1920, 1080},
    {4, 2560, 1440}, {5, 3840, 2160}, {6, 1280, 800}, {7, 1920, 1200},
    {8, 1280, 960}, {9, 1600, 1200}, {10, 1920, 1440},
};
constexpr uint32_t kWindowPresetCustom = 11;
uint32_t preset_from_size(int width, int height) {
    for (const auto& preset : kWindowPresets) {
        if (preset.width == width && preset.height == height) return preset.value;
    }
    return kWindowPresetCustom;
}

enum class Track : uint32_t { Original, Extended, Full, Custom };
constexpr float kExtendedDrawDistance = 100.0f;

Track track_from_settings(bool full_track, float draw_distance) {
    const bool extended = draw_distance == 0.0f || draw_distance >= kExtendedDrawDistance;
    if (full_track && extended) return Track::Full;
    if (!full_track && extended) return Track::Extended;
    if (!full_track && draw_distance == 1.0f) return Track::Original;
    return Track::Custom;
}

bool overridden(std::initializer_list<const char*> names) {
    for (const char* name : names)
        if (std::getenv(name) != nullptr) return true;
    return false;
}

bool track_overridden() { return overridden({"AERO_FULL_TRACK", "AERO_DRAW_DISTANCE_SCALE"}); }
bool car_detail_overridden() { return overridden({"AERO_FORCE_FULL_LOD"}); }

enum class Quality : uint32_t { Low, Standard, High, Custom };

struct QualityValues {
    Resolution resolution;
    int supersampling;
    Antialiasing antialiasing;
    HighPrecisionFramebuffer color;
    Track track;
    bool full_car_detail;
};

Antialiasing supported_antialiasing(Config& page, Antialiasing requested) {
    const auto index = page.get_config_schema().options_by_id.at("msaa_option");
    if (page.is_config_option_disabled(index)) return Antialiasing::None;
    while (requested != Antialiasing::None && page.get_enum_option_disabled(index, uint32_t(requested)))
        requested = Antialiasing(uint32_t(requested) - 1);
    return requested;
}

QualityValues quality_values(Config& page, Quality quality) {
    const auto defaults = aero::config::default_graphics_config();
    QualityValues values{defaults.res_option, defaults.ds_option, defaults.msaa_option,
                         defaults.hpfb_option, Track::Full, false};
    if (quality == Quality::Low) {
        values = {Resolution::Original, 1, Antialiasing::None,
                  HighPrecisionFramebuffer::Off, Track::Original, false};
    } else if (quality == Quality::High) {
        values.antialiasing = Antialiasing::MSAA4X;
        values.full_car_detail = true;
    }
    values.antialiasing = supported_antialiasing(page, values.antialiasing);
    return values;
}

template <typename T>
T staged(Config& page, const char* id) {
    return static_cast<T>(std::get<uint32_t>(page.get_temp_option_value(id)));
}

bool matches(Config& page, const QualityValues& values) {
    return staged<Resolution>(page, "res_option") == values.resolution &&
           (values.resolution == Resolution::Auto || staged<int>(page, "ds_option") == values.supersampling) &&
           supported_antialiasing(page, staged<Antialiasing>(page, "msaa_option")) == values.antialiasing &&
           staged<HighPrecisionFramebuffer>(page, "hpfb_option") == values.color &&
           (track_overridden() || staged<Track>(page, "track_visibility") == values.track) &&
           (car_detail_overridden() ||
            std::get<bool>(page.get_temp_option_value("force_full_lod")) == values.full_car_detail);
}

void stage_quality(Config& page, Quality quality) {
    const auto values = quality_values(page, quality);
    page.update_option_value("res_option", uint32_t(values.resolution));
    page.update_option_value("ds_option", uint32_t(values.supersampling));
    page.update_option_value("msaa_option", uint32_t(values.antialiasing));
    page.update_option_value("hpfb_option", uint32_t(values.color));
    if (!track_overridden()) page.update_option_value("track_visibility", uint32_t(values.track));
    if (!car_detail_overridden()) page.update_option_value("force_full_lod", values.full_car_detail);
    if (quality == Quality::Low) {
        page.update_option_value("rr_option", uint32_t(RefreshRate::Original));
    } else if (staged<RefreshRate>(page, "rr_option") == RefreshRate::Original) {
        page.update_option_value("rr_option",
                                 uint32_t(aero::config::default_graphics_config().rr_option));
    }
}

Quality detect_quality(Config& page) {
    for (auto candidate : {Quality::Low, Quality::Standard, Quality::High})
        if (matches(page, quality_values(page, candidate))) return candidate;
    return Quality::Custom;
}

struct PictureChoices {
    GraphicsConfig graphics;
    Track track;
    bool force_full_lod;
    std::array<float, AERO_SETTING_COUNT> settings;
};

PictureChoices picture_choices(Config& page, bool staged_values) {
    const auto value = [&](const char* id) {
        return staged_values ? page.get_temp_option_value(id) : page.get_option_value(id);
    };
    PictureChoices choices{seeded, Track(std::get<uint32_t>(value("track_visibility"))),
                           std::get<bool>(value("force_full_lod")), {}};
#define ENUM(field) \
    choices.graphics.field = static_cast<decltype(choices.graphics.field)>(std::get<uint32_t>(value(#field)))
    ENUM(res_option); ENUM(wm_option); ENUM(hr_option); ENUM(api_option);
    ENUM(ar_option); ENUM(msaa_option); ENUM(rr_option); ENUM(hpfb_option); ENUM(ds_option);
#undef ENUM
    choices.graphics.rr_manual_value = int(std::get<double>(value("rr_manual_value")));
    choices.graphics.developer_mode = std::get<bool>(value("developer_mode"));
    for (const AeroSetting setting : settings_on_page("graphics"))
        choices.settings[setting] = setting_from_page(setting, value(aero::options::describe(setting).key));
    return choices;
}

void overlay_choices(ExperienceState& state, const PictureChoices& choices) {
    if (choices.track != Track::Custom && !track_overridden()) {
        state.full_track = choices.track == Track::Full;
        state.draw_distance_scale = choices.track == Track::Original ? 1.0f : kExtendedDrawDistance;
    }
    if (!car_detail_overridden()) state.force_full_lod = choices.force_full_lod;
    for (const AeroSetting setting : settings_on_page("graphics"))
        if (!aero::options::overridden(setting)) state.settings[setting] = choices.settings[setting];
}

ExperienceState staged_experience(Config& page) {
    auto state = aero::config::experience_state();
    if (experience_base) state = with_preset(state, *experience_base, aero::config::max_antialiasing());
    const auto choices = picture_choices(page, true);
    state.graphics = choices.graphics;
    overlay_choices(state, choices);
    return state;
}

void stage_experience(Config& page, ExperiencePreset preset) {
    experience_base = preset;
    auto state = staged_experience(page);
    state = with_preset(state, preset, aero::config::max_antialiasing());
#define ENUM(field) page.update_option_value(#field, uint32_t(state.graphics.field))
    ENUM(res_option); ENUM(ds_option); ENUM(ar_option); ENUM(hr_option);
    ENUM(msaa_option); ENUM(rr_option); ENUM(hpfb_option);
#undef ENUM
    if (!track_overridden()) {
        page.update_option_value("track_visibility",
                                 uint32_t(track_from_settings(state.full_track, state.draw_distance_scale)));
    }
    if (!car_detail_overridden()) page.update_option_value("force_full_lod", state.force_full_lod);
    for (const AeroSetting setting : settings_on_page("graphics")) {
        if (aero::options::overridden(setting)) continue;
        page.update_option_value(aero::options::describe(setting).key, setting_to_page(setting, state.settings[setting]));
    }
}

ExperiencePreset detect_experience(Config& page) {
    if (aero::config::experience_preset_locked()) return aero::config::current_experience_preset();
    return detect_experience_preset(staged_experience(page), aero::config::max_antialiasing());
}

void refresh_graphics_layout() {
    if (updating_graphics) return;
    updating_graphics = true;
    auto& page = recompui::config::get_config("graphics");
    page.apply_option_value("show_advanced");

    if (page.is_dirty()) {
        const auto detected = detect_quality(page);
        if (staged<Quality>(page, "quality") != detected)
            page.update_option_value("quality", uint32_t(detected));
        const auto experience = detect_experience(page);
        if (staged<ExperiencePreset>(page, "experience") != experience)
            page.update_option_value("experience", uint32_t(experience));
    } else {
        experience_base.reset();
    }
    page.update_option_enum_details("experience",
        staged<ExperiencePreset>(page, "experience") == ExperiencePreset::Custom ? "Custom" : "");
    const auto quality = staged<Quality>(page, "quality");
    page.update_option_enum_details("quality", quality == Quality::Custom ? "Custom" : "");
    page.update_option_enum_details("track_visibility",
        staged<Track>(page, "track_visibility") == Track::Custom ? "Custom" : "");

#if defined(__ANDROID__)
    constexpr bool desktop = false;
#else
    constexpr bool desktop = true;
#endif
    const bool advanced = std::get<bool>(page.get_temp_option_value("show_advanced"));
    page.update_option_hidden("wm_option", !desktop);
    page.update_option_hidden("window_size",
        !desktop || staged<WindowMode>(page, "wm_option") == WindowMode::Fullscreen);
    page.update_option_hidden("rr_manual_value",
        staged<RefreshRate>(page, "rr_option") != RefreshRate::Manual);
    page.update_option_hidden("ds_option",
        !advanced || staged<Resolution>(page, "res_option") == Resolution::Auto);
    for (const char* id : {"res_option", "msaa_option", "hpfb_option", "force_full_lod", "hr_option"})
        page.update_option_hidden(id, !advanced);
    for (const char* id : {"api_option", "developer_mode", "texture_dump"})
        page.update_option_hidden(id, !advanced || !desktop);
    for (const char* id : {"texture_filtering", "anisotropic_filtering", "upscale_2d", "vi_filtering"})
        page.update_option_hidden(id, !advanced);
    const bool custom_effects = staged<int>(page, "post_process_preset") == POST_PROCESS_CUSTOM;
    for (const char* id : {"bloom_intensity", "speed_blur_strength", "tonemap_mode", "vignette_strength"})
        page.update_option_hidden(id, !custom_effects);
    const bool dynamic = std::get<bool>(page.get_temp_option_value("drs_enabled"));
    for (const char* id : {"drs_target_fps", "drs_min_scale", "drs_max_scale"}) page.update_option_hidden(id, !dynamic);
    page.update_option_hidden("drs_manual_fps",
        !dynamic || staged<int>(page, "drs_target_fps") != DRS_TARGET_MANUAL);
    page.update_option_hidden("perf_overlay_corner", staged<int>(page, "perf_overlay") == PERF_OVERLAY_OFF);
    updating_graphics = false;
}

void seed_graphics() {
    auto& page = recompui::config::get_config("graphics");
    updating_graphics = true;
    experience_base.reset();
    seeded = aero::config::effective_graphics();
#define ENUM(field) sync(page, #field, uint32_t(seeded.field))
    ENUM(res_option); ENUM(wm_option); ENUM(hr_option); ENUM(api_option);
    ENUM(ar_option); ENUM(msaa_option); ENUM(rr_option); ENUM(hpfb_option); ENUM(ds_option);
#undef ENUM
    sync(page, "rr_manual_value", double(seeded.rr_manual_value));
    sync(page, "developer_mode", seeded.developer_mode);
    seeded_dump = aero::config::texture_dump_dir();
    sync(page, "texture_dump", seeded_dump);
    seeded_track = uint32_t(track_from_settings(aero::config::full_track(), aero::config::draw_distance_scale()));
    sync(page, "track_visibility", seeded_track);
    sync(page, "force_full_lod", aero::config::force_full_lod());
    const uint32_t live_preset = preset_from_size(aero::config::window_size().width,
                                                  aero::config::window_size().height);
    sync(page, "window_size", live_preset);
    page.update_enum_option_disabled("window_size", kWindowPresetCustom,
                                     live_preset != kWindowPresetCustom);
    sync_settings(page, "graphics");
    sync(page, "quality", uint32_t(detect_quality(page)));
    sync(page, "experience", uint32_t(detect_experience(page)));
    updating_graphics = false;
    refresh_graphics_layout();
    page.revert_temp_config();
}

void seed_gameplay() {
    auto& page = recompui::config::get_config("gameplay");
    sync(page, "easy_turbo", aero::config::easy_turbo_boost());
    sync(page, "easy_turbo_player2", aero::config::easy_turbo_boost_player2());
    sync(page, "simulation_rate", uint32_t(aero::config::simulation_rate()));
    sync_settings(page, "gameplay");
    for (const auto& entry : aero::cheats::catalog)
        sync(page, entry.id, aero::cheats::enabled(entry.cheat));
}

std::string player_prefix(int player) { return "player" + std::to_string(player + 1) + "_"; }

void refresh_rumble_motion_layout() {
    auto& page = recompui::config::get_config("rumble_motion");
    const bool advanced = std::get<bool>(page.get_option_value("show_advanced"));
    for (int player = 0; player < 2; ++player) {
        const auto prefix = player_prefix(player);
        const bool tilt = std::get<bool>(page.get_option_value(prefix + "tilt"));
        page.update_option_hidden(prefix + "recenter", !tilt);
        page.update_option_hidden(prefix + "sensitivity", !tilt);
        page.update_option_hidden(prefix + "collision_strength", !advanced);
        page.update_option_hidden(prefix + "turbo_strength", !advanced);
        page.update_option_hidden(prefix + "dead_zone", !advanced || !tilt);
    }
}

void seed_rumble() {
    auto& page = recompui::config::get_config("rumble_motion");
    for (int player = 0; player < 2; ++player) {
        const auto prefix = player_prefix(player);
        const auto settings = aero::config::rumble_settings(player);
        sync(page, (prefix + "strength").c_str(), double(settings.strength));
        sync(page, (prefix + "collision_strength").c_str(),
             settings.collision_enabled ? double(settings.collision_strength) : 0.0);
        sync(page, (prefix + "turbo_strength").c_str(),
             settings.turbo_enabled ? double(settings.turbo_strength) : 0.0);
    }
}

void add_percent(Config& page, const std::string& id, const char* name, const char* description,
                 int initial, std::function<void(int)> setter) {
    page.add_number_option(id, name, description, 0, 100, 5, 0, true, initial);
    page.add_option_change_callback(id,
        [setter](ConfigValueVariant value, ConfigValueVariant, OptionChangeContext context) {
            if (context == OptionChangeContext::Permanent)
                enqueue([setter, percent = int(std::get<double>(value))] { setter(percent); });
        });
}

void update_rumble(int player, void (*edit)(haptics::Settings&, int), int percent) {
    auto settings = aero::config::rumble_settings(player);
    edit(settings, percent);
    aero::config::set_rumble_settings(player, settings);
}

void refresh_motion_availability(int player) {
    auto& page = recompui::config::get_config("rumble_motion");
    const auto prefix = player_prefix(player);
    const bool available = gyro::available(player);
    const bool enabled = aero::config::gyro_settings(player).enabled;
    page.update_option_disabled(prefix + "tilt", !available && !enabled);
    page.update_option_disabled(prefix + "recenter", !available || !enabled);
}

void add_motion_callback(Config& page, const std::string& id, int player,
                         void (*edit)(gyro::Settings&, const ConfigValueVariant&)) {
    page.add_option_change_callback(id,
        [player, edit](ConfigValueVariant value, ConfigValueVariant, OptionChangeContext context) {
            if (context != OptionChangeContext::Permanent) return;
            enqueue([player, edit, value] {
                auto settings = aero::config::gyro_settings(player);
                edit(settings, value);
                aero::config::set_gyro_settings(player, settings);
                refresh_motion_availability(player);
            });
            refresh_rumble_motion_layout();
        });
}

void create_rumble_motion_page() {
    auto& page = recompui::config::create_config_tab("Rumble & Motion", "rumble_motion", false);
    page.external_storage = true;
    page.set_load_callback([] {
        seed_rumble();
        refresh_motion_settings();
    });
    const auto disabled_by_env = [](const char* name) {
        const char* value = std::getenv(name);
        return value && std::strcmp(value, "0") == 0;
    };
    const bool muted = disabled_by_env("AERO_RUMBLE");
    const bool turbo_muted = disabled_by_env("AERO_RUMBLE_TURBO");

    for (int player = 0; player < 2; ++player) {
        const auto prefix = player_prefix(player);
        const auto motion = aero::config::gyro_settings(player);
        recompui::config::add_section("rumble_motion", prefix + "strength",
                                      "Player " + std::to_string(player + 1));
        add_percent(page, prefix + "strength", "Rumble",
            "How strongly this player's controller vibrates. 0% turns rumble off.",
            aero::config::rumble_settings(player).strength, [player](int percent) {
                update_rumble(player, [](haptics::Settings& s, int v) { s.strength = v; }, percent);
            });
        if (muted) lock(page, prefix + "strength", {"AERO_RUMBLE"});
        page.add_bool_option(prefix + "tilt", "Tilt steering", gyro::description(player), motion.enabled);
        add_motion_callback(page, prefix + "tilt", player,
            [](gyro::Settings& s, const ConfigValueVariant& v) { s.enabled = std::get<bool>(v); });
        page.add_enum_option(prefix + "recenter", "Steering centre",
            "Hold the controller like a steering wheel at a comfortable angle, choose Set centre, "
            "then keep still for half a second. Do this again after restarting the game or whenever steering drifts.",
            {{0u, "Recenter", "Set centre"}}, 1u);
        page.add_option_change_callback(prefix + "recenter",
            [player, id = prefix + "recenter"](ConfigValueVariant value, ConfigValueVariant, OptionChangeContext context) {
                if (context != OptionChangeContext::Permanent || std::get<uint32_t>(value) != 0) return;
                enqueue([player] { gyro::calibrate(player); });
                recompui::config::get_config("rumble_motion").update_option_value(id, 1u);
            });
        page.add_number_option(prefix + "sensitivity", "Tilt sensitivity",
            "Higher values steer further for the same tilt. At 1, a 30 degree tilt is full lock; at 2, 15 degrees.",
            0.25, 4.0, 0.25, 2, false, motion.sensitivity);
        add_motion_callback(page, prefix + "sensitivity", player,
            [](gyro::Settings& s, const ConfigValueVariant& v) { s.sensitivity = float(std::get<double>(v)); });
    }

    recompui::config::add_section("rumble_motion", "show_advanced", "Advanced");
    page.add_bool_option("show_advanced", "Show advanced settings",
        "Tune collision and Turbo rumble separately, and set the tilt dead zone.", false);
    page.add_option_change_callback("show_advanced",
        [](ConfigValueVariant, ConfigValueVariant, OptionChangeContext) { refresh_rumble_motion_layout(); });
    for (int player = 0; player < 2; ++player) {
        const auto prefix = player_prefix(player);
        const auto rumble = aero::config::rumble_settings(player);
        recompui::config::add_section("rumble_motion", prefix + "collision_strength",
                                      "Player " + std::to_string(player + 1) + " advanced");
        add_percent(page, prefix + "collision_strength", "Collision rumble",
            "Vibration when you hit something, as a share of this player's Rumble setting. 0% turns it off.",
            rumble.collision_enabled ? rumble.collision_strength : 0, [player](int percent) {
                update_rumble(player, [](haptics::Settings& s, int v) {
                    s.collision_enabled = v > 0;
                    if (v > 0) s.collision_strength = v;
                }, percent);
            });
        if (muted) lock(page, prefix + "collision_strength", {"AERO_RUMBLE"});
        add_percent(page, prefix + "turbo_strength", "Turbo rumble",
            "Vibration while Turbo is active, as a share of this player's Rumble setting. 0% turns it off.",
            rumble.turbo_enabled ? rumble.turbo_strength : 0, [player](int percent) {
                update_rumble(player, [](haptics::Settings& s, int v) {
                    s.turbo_enabled = v > 0;
                    if (v > 0) s.turbo_strength = v;
                }, percent);
            });
        if (muted) lock(page, prefix + "turbo_strength", {"AERO_RUMBLE"});
        else if (turbo_muted) lock(page, prefix + "turbo_strength", {"AERO_RUMBLE_TURBO"});
        page.add_number_option(prefix + "dead_zone", "Tilt dead zone (degrees)",
            "Ignores small movements around the centre so the craft holds a straight line.",
            0, 5, 0.5, 1, false, aero::config::gyro_settings(player).dead_zone);
        add_motion_callback(page, prefix + "dead_zone", player,
            [](gyro::Settings& s, const ConfigValueVariant& v) { s.dead_zone = float(std::get<double>(v)); });
    }
    rumble_motion_created = true;
    refresh_motion_settings();
}

std::vector<std::string> music_packs;

uint32_t music_pack_index(const std::string& id) {
    const auto found = std::find(music_packs.begin(), music_packs.end(), id);
    return found == music_packs.end() ? 0 : uint32_t(found - music_packs.begin());
}

void seed_audio() {
    auto& page = recompui::config::get_config("audio");
    sync(page, "master_volume", double(aero::config::master_volume()));
    sync(page, "master_muted", aero::config::master_muted());
    sync_settings(page, "audio");
    sync(page, "music_pack", music_pack_index(aero::config::music_pack()));
}

void create_audio_page() {
    auto& page = recompui::config::create_config_tab("Audio", "audio", false);
    page.external_storage = true;
    page.set_load_callback(seed_audio);
    add_percent(page, "master_volume", "Volume",
        "How loud the whole game is. The balance between music and effects stays as set in the game's own options.",
        aero::config::master_volume(), aero::config::set_master_volume);
    page.add_bool_option("master_muted", "Mute",
        "Silences the game. Your volume is remembered for when you unmute.",
        aero::config::master_muted());
    std::vector<ConfigValueVariant> mute_values = {true};
    if (std::getenv("AERO_MASTER_VOLUME") != nullptr) mute_values.push_back(false);
    page.add_option_disable_dependency("master_volume", "master_muted", mute_values);
    lock(page, "master_volume", {"AERO_MASTER_VOLUME"});
    page.add_option_change_callback("master_muted",
        [](ConfigValueVariant value, ConfigValueVariant, OptionChangeContext context) {
            if (context == OptionChangeContext::Permanent)
                enqueue([muted = std::get<bool>(value)] { aero::config::set_master_muted(muted); });
        });
    add_settings(page, "audio");
    music_packs = {std::string()};
    std::vector<recomp::config::ConfigOptionEnumOption> soundtracks{{0u, "Original", "Original"}};
    const auto offer = [&](const std::string& id, const std::string& label) {
        soundtracks.emplace_back(uint32_t(music_packs.size()), "pack" + std::to_string(music_packs.size()), label);
        music_packs.push_back(id);
    };
    for (const auto& pack : aero::music::installed_packs()) offer(pack.id, pack.name);
    const std::string selected = aero::config::music_pack();
    if (music_pack_index(selected) == 0 && !selected.empty()) offer(selected, selected + " (not installed)");
    page.add_enum_option("music_pack", "Soundtrack",
        "Plays a music pack in place of the game's own songs. Songs the pack does not include stay original. "
        "Put packs in the music folder and restart to list them here.",
        soundtracks, music_pack_index(selected));
    if (std::getenv("AERO_MUSIC_PACK") != nullptr) lock(page, "music_pack", {"AERO_MUSIC_PACK"});
    else if (aero::options::run_preset() == aero::options::RunPreset::Authentic)
        lock(page, "music_pack", {"AERO_EXPERIENCE_PRESET"});
    page.add_option_change_callback("music_pack",
        [](ConfigValueVariant value, ConfigValueVariant, OptionChangeContext context) {
            if (context != OptionChangeContext::Permanent) return;
            enqueue([id = music_packs.at(std::get<uint32_t>(value))] {
                aero::config::set_music_pack(id);
                aero::music::select_pack(id);
            });
        });
}

void create_camera_page() {
    auto& page = recompui::config::create_config_tab("Camera & HUD", "camera", false);
    page.external_storage = true;
    page.set_load_callback([] { sync_settings(recompui::config::get_config("camera"), "camera"); });
    add_settings(page, "camera");
}

void save_graphics() {
    auto& page = recompui::config::get_config("graphics");
    const auto choices = picture_choices(page, false);
    const auto edited = choices.graphics;
    const auto dump = std::get<std::string>(page.get_option_value("texture_dump"));
    const uint32_t track = uint32_t(choices.track);
    const bool track_changed = track != seeded_track && track != uint32_t(Track::Custom);
    const uint32_t picked_preset = std::get<uint32_t>(page.get_option_value("window_size"));
    std::vector<AeroSetting> changed_settings;
    for (const AeroSetting setting : settings_on_page("graphics"))
        if (choices.settings[setting] != aero_setting(setting)) changed_settings.push_back(setting);
    enqueue([choices, edited, before = seeded, dump, picked_preset, track, track_changed, changed_settings,
             preset = experience_base] {
        auto cfg = aero::config::current_graphics();
#define MERGE(field) if (edited.field != before.field) cfg.field = edited.field
        MERGE(res_option); MERGE(wm_option); MERGE(hr_option); MERGE(api_option);
        MERGE(ar_option); MERGE(msaa_option); MERGE(rr_option); MERGE(hpfb_option);
        MERGE(ds_option); MERGE(rr_manual_value); MERGE(developer_mode);
#undef MERGE
        const auto live = aero::config::window_size();
        auto size = live;
        for (const auto& preset : kWindowPresets) {
            if (preset.value == picked_preset) {
                size = {preset.width, preset.height};
                break;
            }
        }
        const bool resized = size.width != live.width || size.height != live.height;
        aero::config::apply_graphics_settings(cfg, size,
            aero::config::texture_pack_path(), dump, !preset, choices.force_full_lod);
        if (preset) {
            auto state = with_preset(aero::config::experience_state(), *preset, aero::config::max_antialiasing());
            overlay_choices(state, choices);
            state.graphics = cfg;
#define TAKE(field) state.graphics.field = edited.field
            TAKE(res_option); TAKE(ds_option); TAKE(ar_option); TAKE(hr_option);
            TAKE(msaa_option); TAKE(rr_option); TAKE(hpfb_option);
#undef TAKE
            const std::string soundtrack = aero::config::music_pack();
            aero::config::apply_experience_state(state);
            reload_soundtrack(soundtrack);
        } else {
            for (const AeroSetting setting : changed_settings)
                aero::config::set_setting(setting, choices.settings[setting]);
        }
        if (track_changed && !preset) {
            aero::config::set_full_track(track == uint32_t(Track::Full));
            aero::config::set_draw_distance_scale(track == uint32_t(Track::Original) ? 1.0f : kExtendedDrawDistance);
        }
        if (resized || edited.wm_option != before.wm_option) apply_window_settings();
        refresh_settings();
    });
    seeded = edited;
    seeded_dump = dump;
    seeded_track = track;
    experience_base.reset();
}

void create_gameplay_page() {
    auto& page = recompui::config::create_config_tab("Gameplay", "gameplay", false);
    page.external_storage = true;
    page.set_load_callback(seed_gameplay);
    struct Assist { const char* id; const char* name; bool initial; void (*setter)(bool); const char* env; };
    const Assist assists[] = {
        {"easy_turbo", "Easy Turbo: Player 1", aero::config::easy_turbo_boost(),
         aero::config::set_easy_turbo_boost, "AERO_EASY_TURBO"},
        {"easy_turbo_player2", "Easy Turbo: Player 2", aero::config::easy_turbo_boost_player2(),
         aero::config::set_easy_turbo_boost_player2, "AERO_EASY_TURBO_P2"},
    };
    recompui::config::add_section("gameplay", "easy_turbo", "Driving assists");
    for (const auto& assist : assists) {
        page.add_bool_option(assist.id, assist.name,
            "One-button boosts. Press Turbo during a race to boost, and hold Accelerate through the countdown "
            "for a boost start. Your engine can still overheat."
            "<br /><br />Turbo is R or E on a keyboard and the right trigger or shoulder on a gamepad. "
            "Change it in Controls.", assist.initial);
        lock(page, assist.id, {assist.env});
        page.add_option_change_callback(assist.id,
            [setter = assist.setter](ConfigValueVariant value, ConfigValueVariant, OptionChangeContext context) {
                if (context == OptionChangeContext::Permanent)
                    enqueue([setter, enabled = std::get<bool>(value)] { setter(enabled); });
            });
    }
    recompui::config::add_section("gameplay", "simulation_rate", "Simulation");
    page.add_enum_option("simulation_rate", "Simulation rate",
        "How often craft physics and collisions run. Original matches the Nintendo 64 game exactly. "
        "Higher rates handle and collide in finer steps, so races do not play out identically."
        "<br /><br />Time Trial, replays and demos always use Original, because ghosts depend on it. "
        "This does not change the frame rate, which is in Graphics.",
        {{30u, "Original", "Original (30 Hz)"}, {60u, "60", "60 Hz"}, {120u, "120", "120 Hz"}},
        uint32_t(aero::config::simulation_rate()));
    lock(page, "simulation_rate", {"AERO_SIM_RATE"});
    if (aero::config::experience_preset_locked()) lock(page, "simulation_rate", {"AERO_EXPERIENCE_PRESET"});
    page.add_option_change_callback("simulation_rate",
        [](ConfigValueVariant value, ConfigValueVariant, OptionChangeContext context) {
            if (context == OptionChangeContext::Permanent)
                enqueue([rate = std::get<uint32_t>(value)] { aero::config::set_simulation_rate(int(rate)); });
        });
    add_settings(page, "gameplay");
    recompui::config::add_section("gameplay", aero::cheats::catalog.front().id, "Cheats (reset when you quit)");
    for (const auto& entry : aero::cheats::catalog) {
        page.add_bool_option(entry.id, entry.name, entry.description, aero::cheats::enabled(entry.cheat));
        page.add_option_change_callback(entry.id,
            [cheat = entry.cheat](ConfigValueVariant value, ConfigValueVariant, OptionChangeContext context) {
                if (context == OptionChangeContext::Permanent)
                    aero::cheats::set_enabled(cheat, std::get<bool>(value));
            });
    }
}

std::string frame_rate_description(int refresh_rate) {
    std::string text = "Higher frame rates look smoother. Game speed stays the same."
        "<br /><br />Original keeps the Nintendo 64 frame rate. Match display follows your screen. "
        "Custom lets you pick a number, which helps if you use an external frame limiter.";
    if (refresh_rate > 0)
        text += "<br /><br />Your display: " + std::to_string(refresh_rate) + " Hz.";
    return text;
}

void create_graphics_page() {
    auto& page = recompui::config::create_config_tab("Graphics", "graphics", true);
    page.external_storage = true;
    page.set_load_callback(seed_graphics);
    page.set_save_callback(save_graphics);
    const auto defaults = aero::config::default_graphics_config();

    recompui::config::add_section("graphics", "experience", "Experience");
    page.add_enum_option("experience", "Experience preset", experience_description(),
        {{ExperiencePreset::Authentic1997, "Authentic", "Authentic 1997"},
         {ExperiencePreset::Modern2026, "Modern", "Modern 2026"}}, ExperiencePreset::Custom);

    recompui::config::add_section("graphics", "wm_option", "Display");
    page.add_enum_option("wm_option", "Window mode",
        "Play in a window or fill the screen. F11 or Alt + Enter switches at any time.",
        {{WindowMode::Windowed, "Windowed"}, {WindowMode::Fullscreen, "Fullscreen"}}, defaults.wm_option);
    std::vector<recomp::config::ConfigOptionEnumOption> sizes;
    for (const auto& preset : kWindowPresets) {
        const auto name = std::to_string(preset.width) + " x " + std::to_string(preset.height);
        sizes.emplace_back(preset.value, name, name);
    }
    sizes.emplace_back(kWindowPresetCustom, "Custom", "Custom");
    page.add_enum_option("window_size", "Window size", "The size of the game window.", sizes,
        preset_from_size(aero::config::window_size().width, aero::config::window_size().height));
    page.add_enum_option("ar_option", "Aspect ratio",
        "Fill screen shows more of the track at the sides on a widescreen display. "
        "Original keeps the 4:3 picture with bars at the sides.",
        {{AspectRatio::Original, "Original", "Original 4:3"}, {AspectRatio::Expand, "Expand", "Fill screen"}},
        defaults.ar_option);
    page.add_enum_option("rr_option", "Frame rate", frame_rate_description(0),
        {{RefreshRate::Original, "Original"}, {RefreshRate::Display, "Display", "Match display"},
         {RefreshRate::Manual, "Manual", "Custom"}}, defaults.rr_option);
    page.add_number_option("rr_manual_value", "Custom frame rate", "The frame rate to aim for.",
        20, 240, 1, 0, false, defaults.rr_manual_value);

    recompui::config::add_section("graphics", "quality", "Quality");
    page.add_enum_option("quality", "Graphics quality",
        "Start here. Each choice sets track visibility and the picture settings under Advanced for you."
        "<br /><br />Low is for weaker hardware and also uses the original frame rate. Standard suits most computers. "
        "High adds smoother edges and full detail on distant craft."
        "<br /><br />Custom means you have changed one of those settings yourself.",
        {{Quality::Low, "Low"}, {Quality::Standard, "Standard"}, {Quality::High, "High"}}, Quality::Standard);
    page.add_enum_option("track_visibility", "Track visibility",
        "How far ahead you can see the circuit."
        "<br /><br />Original: scenery fades in close to you, as on the Nintendo 64."
        "<br />Extended: nearby sections stay visible much further away."
        "<br />Whole circuit: the entire course is always drawn. This needs the most power and can show "
        "occasional visual glitches.",
        {{Track::Original, "Original"}, {Track::Extended, "Extended"}, {Track::Full, "Full", "Whole circuit"}},
        Track::Full);
    lock(page, "track_visibility", {"AERO_FULL_TRACK", "AERO_DRAW_DISTANCE_SCALE"});

    add_settings(page, "graphics", "effects");
    add_settings(page, "graphics", "performance");

    recompui::config::add_section("graphics", "show_advanced", "Advanced");
    page.add_bool_option("show_advanced", "Show advanced settings",
        "Fine-tune the picture and see troubleshooting options. You do not need these to play.", false);
    page.add_enum_option("res_option", "Resolution",
        "How sharply the game is drawn. Match window is the sharpest. "
        "Original is the Nintendo 64's 240p, and 2x is 480p.",
        {{Resolution::Original, "Original"}, {Resolution::Original2x, "Original2x", "2x"},
         {Resolution::Auto, "Auto", "Match window"}}, defaults.res_option);
    page.add_enum_option("ds_option", "Supersampling",
        "Draws at a higher resolution and shrinks the result for a smoother low-resolution picture. "
        "4x with 2x resolution is very demanding.",
        {{1u, "Off"}, {2u, "2x"}, {3u, "3x"}, {4u, "4x"}}, uint32_t(defaults.ds_option));
    page.add_enum_option("msaa_option", "Anti-aliasing",
        "Smooths jagged edges. Higher values look better and need more graphics power. "
        "Choices your graphics card cannot use are greyed out.",
        {{Antialiasing::None, "None", "Off"}, {Antialiasing::MSAA2X, "MSAA2X", "2x"},
         {Antialiasing::MSAA4X, "MSAA4X", "4x"}, {Antialiasing::MSAA8X, "MSAA8X", "8x"}}, defaults.msaa_option);
    page.add_enum_option("hpfb_option", "Colour precision",
        "High reduces visible bands in skies and fog. Auto uses it when your graphics card handles it well.",
        {{HighPrecisionFramebuffer::Auto, "Auto"}, {HighPrecisionFramebuffer::On, "On", "High"},
         {HighPrecisionFramebuffer::Off, "Off", "Standard"}}, defaults.hpfb_option);
    page.add_bool_option("force_full_lod", "Full detail on distant craft",
        "Draws every craft with its most detailed model, however far away it is. "
        "Craft stay visible as far as Track visibility allows.", aero::config::force_full_lod());
    lock(page, "force_full_lod", {"AERO_FORCE_FULL_LOD"});
    page.add_enum_option("hr_option", "HUD position",
        "Where the race display sits on a wide screen. 16:9 keeps it within easy view on ultrawide displays. "
        "Screen edges moves it all the way out.",
        {{HUDRatioMode::Original, "Original", "Original 4:3"}, {HUDRatioMode::Clamp16x9, "Clamp16x9", "16:9"},
         {HUDRatioMode::Full, "Full", "Screen edges"}}, defaults.hr_option);

    add_settings(page, "graphics", "filtering");

    recompui::config::add_section("graphics", "api_option", "Troubleshooting (restart to apply)");
    page.add_enum_option("api_option", "Graphics API",
        "Leave this on Auto unless the game has display problems. Takes effect after a restart.",
        {{GraphicsApi::Auto, "Auto"},
#if defined(_WIN32)
         {GraphicsApi::D3D12, "D3D12", "Direct3D 12"},
#endif
         {GraphicsApi::Vulkan, "Vulkan"}}, defaults.api_option);
    page.add_bool_option("developer_mode", "Developer overlay",
        "Turns on the renderer's inspection tools. Takes effect after a restart.", defaults.developer_mode);
    page.add_string_option("texture_dump", "Texture dump folder",
        "For texture pack authors: saves the game's textures to this folder. Leave empty to turn off. "
        "Takes effect after a restart.", aero::config::texture_dump_dir());
    lock(page, "texture_dump", {"AERO_TEXTURE_DUMP"});

    for (const char* id : {"wm_option", "rr_option", "res_option", "ds_option", "msaa_option", "hpfb_option",
                           "track_visibility", "force_full_lod", "show_advanced", "ar_option", "hr_option"}) {
        page.add_option_change_callback(id,
            [](ConfigValueVariant, ConfigValueVariant, OptionChangeContext context) {
                if (context == OptionChangeContext::Temporary) refresh_graphics_layout();
            });
    }
    for (const AeroSetting setting : settings_on_page("graphics")) {
        page.add_option_change_callback(aero::options::describe(setting).key,
            [](ConfigValueVariant, ConfigValueVariant, OptionChangeContext context) {
                if (context == OptionChangeContext::Temporary) refresh_graphics_layout();
            });
    }
    page.add_option_change_callback("experience",
        [](ConfigValueVariant value, ConfigValueVariant, OptionChangeContext context) {
            const auto preset = static_cast<ExperiencePreset>(std::get<uint32_t>(value));
            if (context != OptionChangeContext::Temporary || updating_graphics) return;
            auto& page = recompui::config::get_config("graphics");
            if (preset != ExperiencePreset::Custom && page.is_dirty()) {
                updating_graphics = true;
                stage_experience(page, preset);
                updating_graphics = false;
            }
            refresh_graphics_layout();
        });
    if (aero::config::experience_preset_locked()) {
        for (const char* id : {"experience", "quality", "track_visibility", "force_full_lod", "res_option", "ds_option",
                               "ar_option", "hr_option", "msaa_option", "rr_option", "hpfb_option"})
            lock(page, id, {"AERO_EXPERIENCE_PRESET"});
    }
    page.add_option_change_callback("quality",
        [](ConfigValueVariant value, ConfigValueVariant, OptionChangeContext context) {
            const auto quality = static_cast<Quality>(std::get<uint32_t>(value));
            if (context != OptionChangeContext::Temporary || updating_graphics || quality == Quality::Custom) return;
            auto& page = recompui::config::get_config("graphics");
            if (!page.is_dirty()) return;
            updating_graphics = true;
            stage_quality(page, quality);
            updating_graphics = false;
            refresh_graphics_layout();
        });
}

void configure_controls() {
    using recompinput::GameInput;
    using recompinput::InputField;

    recompinput::players::set_single_player_mode(false);
    recompinput::players::set_player_count_range(1, 2);

    recompinput::set_game_input_name(GameInput::A, "Accelerate / Confirm");
    recompinput::set_game_input_description(GameInput::A,
        "Accelerates during a race and confirms menu choices.");
    recompinput::set_game_input_name(GameInput::B, "Brake / Cancel");
    recompinput::set_game_input_description(GameInput::B,
        "Brakes during a race and cancels menu choices.");
    recompinput::set_game_input_name(GameInput::Z, "Drift");
    recompinput::set_game_input_description(GameInput::Z,
        "Activates the vehicle drift control.");
    recompinput::set_game_input_name(GameInput::START, "Pause / Advance");
    recompinput::set_game_input_description(GameInput::START,
        "Pauses a race and advances supported menu screens.");
    recompinput::set_game_input_description(GameInput::L,
        "The Nintendo 64 L button.");
    recompinput::set_game_input_name(GameInput::R, "Turbo / R");
    recompinput::set_game_input_description(GameInput::R,
        "The Nintendo 64 R button. With Easy Turbo on, this starts Turbo during a race.");
    recompinput::set_game_input_description(GameInput::C_UP,
        "The C Up camera control.");
    recompinput::set_game_input_description(GameInput::C_DOWN,
        "The C Down camera control.");
    recompinput::set_game_input_description(GameInput::C_LEFT,
        "The C Left camera control.");
    recompinput::set_game_input_description(GameInput::C_RIGHT,
        "The C Right camera control.");
    recompinput::set_game_input_description(GameInput::X_AXIS_NEG,
        "Steers left.");
    recompinput::set_game_input_description(GameInput::X_AXIS_POS,
        "Steers right.");
    recompinput::set_game_input_description(GameInput::Y_AXIS_POS,
        "Steers up or forward in menus.");
    recompinput::set_game_input_description(GameInput::Y_AXIS_NEG,
        "Steers down or backward in menus.");
    recompinput::set_game_input_description(GameInput::DPAD_UP,
        "The Nintendo 64 D-Pad Up button.");
    recompinput::set_game_input_description(GameInput::DPAD_DOWN,
        "The Nintendo 64 D-Pad Down button.");
    recompinput::set_game_input_description(GameInput::DPAD_LEFT,
        "The Nintendo 64 D-Pad Left button.");
    recompinput::set_game_input_description(GameInput::DPAD_RIGHT,
        "The Nintendo 64 D-Pad Right button.");
    recompinput::set_game_input_name(GameInput::GAME_ACTION_1, "Look behind");
    recompinput::set_game_input_description(GameInput::GAME_ACTION_1,
        "Hold during a race to look behind the craft.");
    recompinput::set_game_input_name(GameInput::GAME_ACTION_2, "Quick restart");
    recompinput::set_game_input_description(GameInput::GAME_ACTION_2,
        "Restarts the race at once with the same craft, course and grid. Ctrl+R always does the same.");
    recompinput::set_game_input_description(GameInput::TOGGLE_MENU,
        "Opens or closes the AeroGauge settings menu.");
    recompinput::set_game_input_description(GameInput::ACCEPT_MENU,
        "Confirms the selected menu action.");
    recompinput::set_game_input_description(GameInput::BACK_MENU,
        "Returns to the previous menu or cancels an action.");
    recompinput::set_game_input_description(GameInput::APPLY_MENU,
        "Applies pending settings changes.");
    recompinput::set_game_input_description(GameInput::TAB_LEFT_MENU,
        "Selects the settings tab to the left.");
    recompinput::set_game_input_description(GameInput::TAB_RIGHT_MENU,
        "Selects the settings tab to the right.");

    recompinput::set_default_mapping_for_keyboard(GameInput::A,
        {InputField::keyboard(SDL_SCANCODE_X)});
    recompinput::set_default_mapping_for_keyboard(GameInput::B,
        {InputField::keyboard(SDL_SCANCODE_C)});
    recompinput::set_default_mapping_for_keyboard(GameInput::Z,
        {InputField::keyboard(SDL_SCANCODE_Z)});
    recompinput::set_default_mapping_for_keyboard(GameInput::L,
        {InputField::keyboard(SDL_SCANCODE_Q)});
    recompinput::set_default_mapping_for_keyboard(GameInput::R,
        {InputField::keyboard(SDL_SCANCODE_E), InputField::keyboard(SDL_SCANCODE_R)});
    recompinput::set_default_mapping_for_keyboard(GameInput::START,
        {InputField::keyboard(SDL_SCANCODE_RETURN)});
    recompinput::set_default_mapping_for_keyboard(GameInput::C_UP,
        {InputField::keyboard(SDL_SCANCODE_I)});
    recompinput::set_default_mapping_for_keyboard(GameInput::C_DOWN,
        {InputField::keyboard(SDL_SCANCODE_K)});
    recompinput::set_default_mapping_for_keyboard(GameInput::C_LEFT,
        {InputField::keyboard(SDL_SCANCODE_J)});
    recompinput::set_default_mapping_for_keyboard(GameInput::C_RIGHT,
        {InputField::keyboard(SDL_SCANCODE_L)});
    recompinput::set_default_mapping_for_keyboard(GameInput::X_AXIS_NEG,
        {InputField::keyboard(SDL_SCANCODE_LEFT), InputField::keyboard(SDL_SCANCODE_A)});
    recompinput::set_default_mapping_for_keyboard(GameInput::X_AXIS_POS,
        {InputField::keyboard(SDL_SCANCODE_RIGHT), InputField::keyboard(SDL_SCANCODE_D)});
    recompinput::set_default_mapping_for_keyboard(GameInput::Y_AXIS_POS,
        {InputField::keyboard(SDL_SCANCODE_UP), InputField::keyboard(SDL_SCANCODE_W)});
    recompinput::set_default_mapping_for_keyboard(GameInput::Y_AXIS_NEG,
        {InputField::keyboard(SDL_SCANCODE_DOWN), InputField::keyboard(SDL_SCANCODE_S)});
    recompinput::set_default_mapping_for_keyboard(GameInput::GAME_ACTION_1,
        {InputField::keyboard(SDL_SCANCODE_V)});
    recompinput::set_default_mapping_for_keyboard(GameInput::GAME_ACTION_2, {});
    recompinput::set_default_mapping_for_controller(GameInput::GAME_ACTION_1,
        {InputField::controller_digital(SDL_CONTROLLER_BUTTON_LEFTSTICK)});
    recompinput::set_default_mapping_for_controller(GameInput::GAME_ACTION_2, {});
    recompinput::set_default_mapping_for_keyboard(GameInput::DPAD_UP, {});
    recompinput::set_default_mapping_for_keyboard(GameInput::DPAD_DOWN, {});
    recompinput::set_default_mapping_for_keyboard(GameInput::DPAD_LEFT, {});
    recompinput::set_default_mapping_for_keyboard(GameInput::DPAD_RIGHT, {});

    recompinput::set_default_mapping_for_controller(GameInput::A,
        {InputField::controller_digital(SDL_CONTROLLER_BUTTON_A)});
    recompinput::set_default_mapping_for_controller(GameInput::B,
        {InputField::controller_digital(SDL_CONTROLLER_BUTTON_B)});
    recompinput::set_default_mapping_for_controller(GameInput::Z,
        {InputField::controller_analog(SDL_CONTROLLER_AXIS_TRIGGERLEFT)});
    recompinput::set_default_mapping_for_controller(GameInput::L,
        {InputField::controller_digital(SDL_CONTROLLER_BUTTON_LEFTSHOULDER)});
    recompinput::set_default_mapping_for_controller(GameInput::R,
        {InputField::controller_digital(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER),
         InputField::controller_analog(SDL_CONTROLLER_AXIS_TRIGGERRIGHT)});
    recompinput::set_default_mapping_for_controller(GameInput::START,
        {InputField::controller_digital(SDL_CONTROLLER_BUTTON_START)});
    recompinput::set_default_mapping_for_controller(GameInput::C_UP,
        {InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTY, false),
         InputField::controller_digital(SDL_CONTROLLER_BUTTON_Y)});
    recompinput::set_default_mapping_for_controller(GameInput::C_DOWN,
        {InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTY),
         InputField::controller_digital(SDL_CONTROLLER_BUTTON_RIGHTSTICK)});
    recompinput::set_default_mapping_for_controller(GameInput::C_LEFT,
        {InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTX, false),
         InputField::controller_digital(SDL_CONTROLLER_BUTTON_X)});
    recompinput::set_default_mapping_for_controller(GameInput::C_RIGHT,
        {InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTX)});
    recompinput::set_default_mapping_for_controller(GameInput::X_AXIS_NEG,
        {InputField::controller_analog(SDL_CONTROLLER_AXIS_LEFTX, false)});
    recompinput::set_default_mapping_for_controller(GameInput::X_AXIS_POS,
        {InputField::controller_analog(SDL_CONTROLLER_AXIS_LEFTX)});
    recompinput::set_default_mapping_for_controller(GameInput::Y_AXIS_POS,
        {InputField::controller_analog(SDL_CONTROLLER_AXIS_LEFTY, false)});
    recompinput::set_default_mapping_for_controller(GameInput::Y_AXIS_NEG,
        {InputField::controller_analog(SDL_CONTROLLER_AXIS_LEFTY)});
}

void create_mods_page() {
    const bool usa = AERO_BRANCH(true, false);
    recompui::config::create_tab(recompui::config::mods::tab_name, recompui::config::mods::id,
        [usa](recompui::ContextId context, recompui::Element* parent) {
            context.create_element<recompui::ModMenu>(parent,
                usa ? texture_pack_entries() : std::vector<recompui::BuiltinMod>{});
        });
    recompui::update_mod_list(false);
}
}

void reload_soundtrack(const std::string& previous) {
    const std::string selected = aero::config::music_pack();
    if (selected != previous) aero::music::select_pack(selected);
}

void refresh_settings() {
    if (!recompui::config::get_config("graphics").is_dirty()) seed_graphics();
    seed_gameplay();
    seed_audio();
    sync_settings(recompui::config::get_config("camera"), "camera");
    seed_rumble();
    refresh_motion_settings();
}

void refresh_motion_settings() {
    if (!rumble_motion_created) return;
    auto& page = recompui::config::get_config("rumble_motion");
    for (int player = 0; player < 2; ++player) {
        const auto prefix = player_prefix(player);
        const auto settings = aero::config::gyro_settings(player);
        sync(page, (prefix + "tilt").c_str(), settings.enabled);
        sync(page, (prefix + "sensitivity").c_str(), double(settings.sensitivity));
        sync(page, (prefix + "dead_zone").c_str(), double(settings.dead_zone));
        refresh_motion_availability(player);
        const char* description = gyro::description(player);
        if (page.get_option(prefix + "tilt").description != description)
            page.update_option_description(prefix + "tilt", description);
        const char* status = gyro::status_label(player);
        if (page.get_enum_option_details(page.get_config_schema().options_by_id.at(prefix + "recenter")) != status)
            page.update_option_enum_details(prefix + "recenter", status);
    }
    refresh_rumble_motion_layout();
}

void set_display_refresh_rate(int refresh_rate) {
    recompui::config::get_config("graphics").update_option_description("rr_option",
        frame_rate_description(refresh_rate));
}

void create_settings() {
    recompui::update_game_mod_id(AERO_BRANCH(aero::mods::game_id, aero::mods::japan_game_id));
    configure_controls();
    auto& general = recompui::config::create_general_tab({.has_rumble_strength = false,
        .has_gyro_sensitivity = false, .has_mouse_sensitivity = false});
    general.external_storage = true;
    recompui::config::set_tab_visible("general", false);
    create_graphics_page();
    create_camera_page();
    create_gameplay_page();
    create_audio_page();
    recompui::config::create_controls_tab();
    create_rumble_motion_page();
    create_mods_page();
}
}

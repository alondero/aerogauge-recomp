#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <vector>

#include "aero_audio.h"
#include "aero_config.h"
#include "aero_experience.h"

using namespace aero::config;
using namespace ultramodern::renderer;

namespace {

int failures = 0;

void expect(bool condition, const std::string& what) {
    if (condition) return;
    std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    ++failures;
}

void set_environment(const char* name, const char* value) {
#if defined(_WIN32)
    _putenv_s(name, value != nullptr ? value : "");
#else
    if (value != nullptr) setenv(name, value, 1);
    else unsetenv(name);
#endif
}

std::string contents(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

int publications = 0;

float another_value(AeroSetting setting, float value) {
    const auto& description = aero::options::describe(setting);
    return value == description.minimum ? description.maximum : description.minimum;
}

void test_every_member(ExperiencePreset preset) {
    const auto maximum = Antialiasing::MSAA8X;
    const ExperienceState original = with_preset(experience_state(), preset, maximum);
    expect(detect_experience_preset(original, maximum) == preset, "a preset detects as itself");
    using Change = std::function<void(ExperienceState&)>;
    const bool authentic = preset == ExperiencePreset::Authentic1997;
    const std::vector<Change> changes = {
        [](auto& state) { state.graphics.res_option = Resolution::Original2x; },
        [&](auto& state) { state.graphics.ar_option = authentic ? AspectRatio::Expand : AspectRatio::Original; },
        [&](auto& state) { state.graphics.hr_option = authentic ? HUDRatioMode::Clamp16x9 : HUDRatioMode::Original; },
        [](auto& state) { state.graphics.msaa_option = Antialiasing::MSAA2X; },
        [](auto& state) { state.graphics.rr_option = RefreshRate::Manual; },
        [](auto& state) { state.graphics.hpfb_option = HighPrecisionFramebuffer::On; },
        [](auto& state) { state.full_track = !state.full_track; },
        [](auto& state) { state.draw_distance_scale = 3.0f; },
        [](auto& state) { state.force_full_lod = !state.force_full_lod; },
        [&](auto& state) { state.simulation_rate = authentic ? 60 : 30; },
    };
    for (size_t i = 0; i < changes.size(); ++i) {
        ExperienceState changed = original;
        changes[i](changed);
        expect(detect_experience_preset(changed, maximum) == ExperiencePreset::Custom,
               "changing member " + std::to_string(i) + " makes the setup custom");
    }
    for (int i = 0; i < AERO_SETTING_COUNT; ++i) {
        const auto setting = AeroSetting(i);
        const auto& description = aero::options::describe(setting);
        const bool governed = (authentic ? description.authentic : description.modern).has_value();
        ExperienceState changed = original;
        changed.settings[i] = another_value(setting, changed.settings[i]);
        expect(detect_experience_preset(changed, maximum) == (governed ? ExperiencePreset::Custom : preset),
               std::string("a change to ") + description.key + " is detected only when the preset governs it");
    }
}

void test_soundtrack() {
    const auto maximum = Antialiasing::MSAA8X;
    ExperienceState state = experience_state();
    state.music_pack = "arranged";
    const auto authentic = with_preset(state, ExperiencePreset::Authentic1997, maximum);
    expect(authentic.music_pack.empty(), "Authentic plays the original songs");
    ExperienceState changed = authentic;
    changed.music_pack = "arranged";
    expect(detect_experience_preset(changed, maximum) == ExperiencePreset::Custom, "Authentic with a pack is custom");
    const auto modern = with_preset(state, ExperiencePreset::Modern2026, maximum);
    expect(modern.music_pack == "arranged" && detect_experience_preset(modern, maximum) == ExperiencePreset::Modern2026,
           "Modern keeps the chosen pack");

    set_music_pack("arranged");
    set_environment("AERO_EXPERIENCE_PRESET", "authentic");
    load_and_apply_graphics();
    expect(music_pack().empty(), "an authentic run plays the original songs");
    set_environment("AERO_MUSIC_PACK", "tested");
    expect(music_pack() == "tested", "the pack's own variable wins over the preset variable");
    set_environment("AERO_MUSIC_PACK", nullptr);
    set_environment("AERO_EXPERIENCE_PRESET", nullptr);
    flush_config_writes();
    load_and_apply_graphics();
    expect(music_pack() == "arranged", "an authentic run keeps the saved pack");
    reset_to_preset(ExperiencePreset::Authentic1997);
    flush_config_writes();
    load_and_apply_graphics();
    expect(music_pack().empty(), "choosing Authentic saves the original soundtrack");
}

void test_antialiasing_limit() {
    const auto modern = with_preset(experience_state(), ExperiencePreset::Modern2026, Antialiasing::MSAA2X);
    expect(modern.graphics.msaa_option == Antialiasing::MSAA2X, "Modern uses the most samples the device has");
    expect(detect_experience_preset(modern, Antialiasing::MSAA2X) == ExperiencePreset::Modern2026,
           "a clamped device still reports Modern");
}

void test_round_trip(const std::filesystem::path& directory) {
    set_max_antialiasing(Antialiasing::MSAA8X);
    for (auto preset : {ExperiencePreset::Modern2026, ExperiencePreset::Authentic1997}) {
        publications = 0;
        reset_to_preset(preset);
        expect(publications == 1, "a preset updates the renderer once");
        flush_config_writes();
        load_and_apply_graphics();
        expect(current_experience_preset() == preset, "a preset survives a restart");
    }
    const auto graphics = contents(directory / "graphics.json");
    const auto enhancements = contents(directory / "enhancements.json");
    set_environment("AERO_EXPERIENCE_PRESET", "modern");
    load_and_apply_graphics();
    expect(experience_preset_locked() && current_experience_preset() == ExperiencePreset::Modern2026,
           "the environment selects a preset for the run");
    expect(aero_setting_int(AERO_SETTING_SKIP_QUALIFYING) == SKIP_QUALIFYING_MID_PACK,
           "the run preset reaches the settings the game reads");
    set_environment("AERO_SKIP_QUALIFYING", "pole");
    load_and_apply_graphics();
    expect(aero_setting_int(AERO_SETTING_SKIP_QUALIFYING) == SKIP_QUALIFYING_POLE,
           "a setting's own variable wins over the preset variable");
    reset_to_preset(ExperiencePreset::Modern2026);
    flush_config_writes();
    expect(contents(directory / "graphics.json") == graphics &&
           contents(directory / "enhancements.json") == enhancements, "a run-only preset never changes saved files");
    set_environment("AERO_SKIP_QUALIFYING", nullptr);
    set_environment("AERO_EXPERIENCE_PRESET", nullptr);
    load_and_apply_graphics();
    expect(current_experience_preset() == ExperiencePreset::Authentic1997, "the saved preset returns afterwards");
}

}

namespace ultramodern::renderer {
void set_graphics_config(const GraphicsConfig&) { ++publications; }
}

namespace aero::audio {
void set_master_gain(float) {}
}

int main() {
    const auto directory = std::filesystem::temp_directory_path() / "aero-experience-preset-test";
    std::filesystem::create_directories(directory);
    set_environment("AERO_GRAPHICS_CONFIG", (directory / "graphics.json").string().c_str());
    set_environment("AERO_ENHANCEMENTS_CONFIG", (directory / "enhancements.json").string().c_str());
    { std::ofstream(directory / "graphics.json") << "{}"; }
    { std::ofstream(directory / "enhancements.json") << "{}"; }
    load_and_apply_graphics();
    test_every_member(ExperiencePreset::Authentic1997);
    test_every_member(ExperiencePreset::Modern2026);
    test_antialiasing_limit();
    test_soundtrack();
    test_round_trip(directory);
    flush_config_writes();
    std::filesystem::remove_all(directory);
    return failures != 0;
}

#ifndef AERO_CONFIG_H
#define AERO_CONFIG_H

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

#include "ultramodern/config.hpp"
#include "aero_haptics.h"
#include "aero_gyro.h"
#include "aero_experience.h"
#include "aero_settings.h"

namespace aero {
namespace config {

std::filesystem::path app_config_dir();

ultramodern::renderer::GraphicsConfig default_graphics_config();

ultramodern::renderer::GraphicsConfig load_and_apply_graphics();

ultramodern::renderer::GraphicsConfig current_graphics();
ultramodern::renderer::GraphicsConfig effective_graphics();
std::string graphics_summary(const ultramodern::renderer::GraphicsConfig& cfg);
void apply_graphics(const ultramodern::renderer::GraphicsConfig& cfg, bool apply_live = true);

void flush_config_writes();

uint64_t config_write_count();

void update_saved_window_mode(ultramodern::renderer::WindowMode wm);

struct WindowSize { int width; int height; };
WindowSize window_size();
void set_window_size(WindowSize size);

void apply_graphics_settings(const ultramodern::renderer::GraphicsConfig& cfg,
                             WindowSize size,
                             std::string texture_pack,
                             std::string texture_dump,
                             bool apply_live = true,
                             std::optional<bool> force_full_lod = std::nullopt);

std::string texture_pack_path();
std::string texture_dump_dir();
void set_texture_pack_path(std::string path);
void set_texture_dump_dir(std::string path);

bool widescreen_fog_match();
void set_widescreen_fog_match(bool enabled);

bool widescreen_sky_match();
void set_widescreen_sky_match(bool enabled);

float draw_distance_scale();
void set_draw_distance_scale(float scale);

bool full_track();
void set_full_track(bool enabled);

bool force_full_lod();
void set_force_full_lod(bool enabled);
extern "C" int aero_force_full_lod_enabled(void);

bool easy_turbo_boost();
void set_easy_turbo_boost(bool enabled);
bool easy_turbo_boost_player2();
void set_easy_turbo_boost_player2(bool enabled);
inline constexpr int kRetailSimulationRate = 30;
int simulation_rate();
void set_simulation_rate(int rate);

haptics::Settings rumble_settings(int player);
void set_rumble_settings(int player, haptics::Settings settings);

gyro::Settings gyro_settings(int player);
void set_gyro_settings(int player, gyro::Settings settings);

void set_setting(AeroSetting setting, float value);
std::string music_pack();
void set_music_pack(std::string id);

void set_max_antialiasing(ultramodern::renderer::Antialiasing maximum);
ultramodern::renderer::Antialiasing max_antialiasing();
ExperienceState experience_state();
void apply_experience_state(const ExperienceState& state);

int master_volume();
void set_master_volume(int percent);
bool master_muted();
void set_master_muted(bool muted);
float master_gain();

#ifdef __cplusplus
extern "C" {
#endif
int aero_easy_turbo_enabled(void);
int aero_easy_turbo_enabled_for_player(int player);
int aero_sim_steps_per_frame(void);
#ifdef __cplusplus
}
#endif

bool harness_log();

std::FILE* open_frame_log(const char* suffix);

}
}

#endif

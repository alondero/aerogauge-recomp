// Persistent user-facing graphics configuration.
//
// ultramodern owns the GraphicsConfig struct and the renderer reacts to
// set_graphics_config(); this port owns persistence. graphics.json uses the
// enum names declared by ultramodern/config.hpp.
#ifndef AERO_CONFIG_H
#define AERO_CONFIG_H

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

#include "ultramodern/config.hpp"
#include "aero_haptics.h"
#include "aero_gyro.h"

namespace aero {
namespace config {

// Per-user persistent data directory (created on demand). Same folder as
// RT64 logs — see aero_paths.h. portable.txt beside the executable keeps
// normal player data in its recompdata folder instead.
//   Windows: %LOCALAPPDATA%\AeroGaugeRecomp
//   else:    $XDG_CONFIG_HOME/AeroGaugeRecomp (or ~/.config/AeroGaugeRecomp)
std::filesystem::path app_config_dir();

// The enhancement-oriented defaults this port ships with (widescreen Expand,
// display-rate interpolated rendering, window-scaled internal resolution).
ultramodern::renderer::GraphicsConfig default_graphics_config();

// Load graphics.json (falling back to defaults for missing/invalid keys), apply it
// via ultramodern::renderer::set_graphics_config, and write the merged file back so
// users always have a complete, editable file on disk. Returns the applied config.
//
// That whole-document write is the module's only one, and it belongs here on
// purpose: once the game is running, every settings change goes through the
// setters below, which queue a debounced background write. Re-writing the file
// from a live path would put a synchronous round trip back in the SDL main
// thread and would replace the batch the writer still owns, so there is
// deliberately no public entry point for it.
ultramodern::renderer::GraphicsConfig load_and_apply_graphics();

// Main-thread snapshot/apply helpers for the native in-game menu. apply_graphics()
// queues the live RT64 update and persists the same value.
ultramodern::renderer::GraphicsConfig current_graphics();
void apply_graphics(const ultramodern::renderer::GraphicsConfig& cfg, bool apply_live = true);

// Block until every queued persistence write has reached the file. The live
// setters return after recording the change in memory; a worker thread coalesces
// those records and writes them once the edits stop for a short window. Call this
// on the quit path so nothing is lost. Safe from any thread except the persistence
// worker itself; a no-op when nothing is pending.
//
// If the writer thread could not be created, this writes the queue itself rather
// than returning with it unwritten. That blocks the calling thread, which is the
// right trade when the alternative is losing the change.
//
// This does not cover an abnormal exit. The crash handler ends the process from a
// signal/exception context where taking a lock is not safe, so a crash discards
// whatever was still inside the debounce window.
void flush_config_writes();

// Files the deferred writer has written, across both JSON files. Counts the
// background worker and the inline fallback above; the synchronous startup writes
// are not counted. Monotonic; diagnostics and the coalescing test only.
uint64_t config_write_count();

// Persist a runtime window-mode change (F11/menu) in the main-thread snapshot.
void update_saved_window_mode(ultramodern::renderer::WindowMode wm);

// Requested window size for windowed mode (from graphics.json; defaults 1600x900,
// chosen 16:9 so AspectRatio::Expand actually widens on first launch).
struct WindowSize { int width; int height; };
WindowSize window_size();
void set_window_size(WindowSize size);

// Apply graphics, window-size, and texture-path changes together. This updates
// the live renderer and writes graphics.json once for one menu Apply action.
void apply_graphics_settings(const ultramodern::renderer::GraphicsConfig& cfg,
                             WindowSize size,
                             std::string texture_pack,
                             std::string texture_dump,
                             bool apply_live = true,
                             std::optional<bool> force_full_lod = std::nullopt);

// RT64 texture-replacement paths. Both are extra graphics.json string keys
// (empty = feature off), overridable by env var for headless capture/testing:
//   texture_pack  / AERO_TEXTURE_PACK  -- legacy override, ahead of Mods packs.
//   texture_dump  / AERO_TEXTURE_DUMP  -- directory RT64 writes every used texture to
//                                          (raw TMEM/RDRAM dumps for offline analysis).
//                                          Enables headless dump without the F1 developer
//                                          overlay.
std::string texture_pack_path();
std::string texture_dump_dir();
void set_texture_pack_path(std::string path);
void set_texture_dump_dir(std::string path);

// Widen the dense 3P/4P split-screen fog to the 1P window/colour.
// graphics.json key "widescreen_fog_match" (default true), overridable by
// AERO_FOG_MATCH_1P=1/0. The rewrite still self-gates on player count >= 3.
bool widescreen_fog_match();
void set_widescreen_fog_match(bool enabled);

// Draw the sky panorama in 3P/4P split screen like 1P/2P.
// graphics.json key "widescreen_sky_match" (default true), overridable by
// AERO_SKY_MATCH_1P=1/0. Only flips a branch that 1P/2P already take.
bool widescreen_sky_match();
void set_widescreen_sky_match(bool enabled);

// Far-clip-plane multiplier for the native guPerspectiveF (draw-distance
// enhancement; see src/aero_draw_distance.h). graphics.json key
// "draw_distance_scale" (default 100.0; 0.0 = infinite far plane,
// 1.0 = the original game's 500-unit far plane, clamped to {0} U [1, 10000]),
// overridable by AERO_DRAW_DISTANCE_SCALE=<float> for A/B capture runs.
float draw_distance_scale();
void set_draw_distance_scale(float scale);

// Register the whole course's geometry every frame instead of the game's 3-zone
// visibility window (the residual large-scale pop-in; see src/aero_full_track.cpp).
// graphics.json key "full_track" (default true), overridable by AERO_FULL_TRACK=1/0.
bool full_track();
void set_full_track(bool enabled);

// Maximum car detail and no car distance rejection (default false).
// graphics.json: force_full_lod; AERO_FORCE_FULL_LOD=1/0 overrides it.
bool force_full_lod();
void set_force_full_lod(bool enabled);
extern "C" int aero_force_full_lod_enabled(void);

// Player-directed Turbo + Boost Start assist (see src/aero_turbo_boost.c).
// Persisted in enhancements.json (default false), overridable by AERO_EASY_TURBO=1/0.
bool easy_turbo_boost();
void set_easy_turbo_boost(bool enabled);
// P2 defaults off independently; AERO_EASY_TURBO_P2 overrides only this player.
bool easy_turbo_boost_player2();
void set_easy_turbo_boost_player2(bool enabled);

// SDL-thread per-player feedback preferences in enhancements.json. Environment
// rumble switches remain launch-time gates and never replace these saved values.
haptics::Settings rumble_settings(int player);
void set_rumble_settings(int player, haptics::Settings settings);

// Per-player motion preferences in enhancements.json. SDL/main thread only,
// serialized with the frontend lock; sensor calibration is never persisted.
gyro::Settings gyro_settings(int player);
void set_gyro_settings(int player, gyro::Settings settings);

// Host master volume and mute in enhancements.json ("master_volume" is a
// percentage in [0, 100], "master_muted" is a boolean). AERO_MASTER_VOLUME
// overrides the saved percentage for one run without changing it.
//
// The port owns persistence; the audio module owns the gain snapshot and the
// host PCM conversion. The effective gain is 0.0 while muted and
// master_volume()/100 otherwise, so the guest's own music/effects/announcer
// balance is never changed and the source is never amplified.
int master_volume();
void set_master_volume(int percent);
bool master_muted();
void set_master_muted(bool muted);
float master_gain();

// C-linkage bridge so the plain-C hook (src/aero_turbo_boost.c) can read the
// toggle without dragging the C++ config machinery into its TU.
#ifdef __cplusplus
extern "C" {
#endif
int aero_easy_turbo_enabled(void);
int aero_easy_turbo_enabled_for_player(int player);
#ifdef __cplusplus
}
#endif

// Low-rate harness diagnostics on the graphics and VI threads. They are off by
// default because synchronous logging on these hot paths can change timing.
// Event-driven logs are not gated.
bool harness_log();

// Open the frame-pacing probe log (AERO_FRAME_LOG=<path>) with an optional suffix on the
// base name (e.g. ".vi" for the VI-thread probe). Returns nullptr when the env var is
// unset; callers should treat the FILE* as fire-and-forget -- the buffered stream never
// fails individual writes and fclose is intentionally skipped at shutdown (process exit
// closes it). Single shared implementation so the gfx and VI probes stay in lock-step.
std::FILE* open_frame_log(const char* suffix);

} // namespace config
} // namespace aero

#endif

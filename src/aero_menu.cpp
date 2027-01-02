
#include "aero_menu.h"
#include "aero_config.h"
#include "aero_experience.h"
#include "aero_mods.h"
#include "aero_region.h"
#include "ui/aero_flight_coach.h"
#include "ui/aero_frontend_settings.h"
#include "ui/aero_modern_hud.h"
#include "ui/aero_perf_overlay.h"
#include "ui/aero_texture_pack_ui.h"
#include "recompui/recompui.h"
#include "recompui/config.h"
#include "recompui/program_config.h"
#include "librecomp/game.hpp"
#include "rt64_render_hooks.h"
#include <SDL.h>
#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>
#include "aero_log.h"

SDL_Window* window = nullptr;
std::vector<recomp::GameEntry> supported_games;
void init_hook(plume::RenderInterface*, plume::RenderDevice*);
void draw_hook(plume::RenderCommandList*, plume::RenderFramebuffer*);
void deinit_hook();

namespace aero::menu {
namespace {
std::recursive_mutex frontend_mutex;
std::atomic<bool> capture{false};
bool ready = false;
enum class Request { None, Open, Close };
Request request = Request::None;
std::vector<std::function<void()>> actions;
std::string pending_mod_error;

ultramodern::renderer::Antialiasing highest_antialiasing(plume::RenderSampleCounts counts) {
    using AA = ultramodern::renderer::Antialiasing;
    if (counts & plume::RenderSampleCount::Bits::COUNT_8) return AA::MSAA8X;
    if (counts & plume::RenderSampleCount::Bits::COUNT_4) return AA::MSAA4X;
    return counts & plume::RenderSampleCount::Bits::COUNT_2 ? AA::MSAA2X : AA::None;
}

void choose_experience(aero::config::ExperiencePreset preset) {
    enqueue([preset] {
        const std::string soundtrack = aero::config::music_pack();
        aero::config::reset_to_preset(preset);
        reload_soundtrack(soundtrack);
        apply_window_settings();
        refresh_settings();
    });
}

void open_experience_prompt() {
    using aero::config::ExperiencePreset;
    if (aero::config::experience_preset_locked()) {
        recompui::open_info_prompt("Experience preset", "AERO_EXPERIENCE_PRESET sets the preset for this run.", "OK", {},
                                   recompui::ButtonStyle::Tertiary);
        return;
    }
    const auto current = aero::config::current_experience_preset();
    const bool modern = current == ExperiencePreset::Modern2026;
    const auto offered = modern ? ExperiencePreset::Authentic1997 : ExperiencePreset::Modern2026;
    recompui::open_choice_prompt("Experience preset", experience_summary(current),
        modern ? "Use Authentic 1997" : "Use Modern 2026", "Keep current",
        [offered] { choose_experience(offered); }, [] {},
        recompui::ButtonStyle::Primary, recompui::ButtonStyle::Tertiary);
}

void initialize(plume::RenderInterface* interface, plume::RenderDevice* device) {
    std::lock_guard lock(frontend_mutex);
    auto& graphics = recompui::config::get_config("graphics");
    const bool samples = device->getCapabilities().sampleLocations;
    graphics.update_option_disabled("msaa_option", !samples);
    if (samples) {
        const auto counts = device->getSampleCountsSupported(plume::RenderFormat::R8G8B8A8_UNORM) &
                            device->getSampleCountsSupported(plume::RenderFormat::D32_FLOAT);
        using AA = ultramodern::renderer::Antialiasing;
        graphics.update_enum_option_disabled("msaa_option", uint32_t(AA::MSAA2X), !(counts & plume::RenderSampleCount::Bits::COUNT_2));
        graphics.update_enum_option_disabled("msaa_option", uint32_t(AA::MSAA4X), !(counts & plume::RenderSampleCount::Bits::COUNT_4));
        graphics.update_enum_option_disabled("msaa_option", uint32_t(AA::MSAA8X), !(counts & plume::RenderSampleCount::Bits::COUNT_8));
        aero::config::set_max_antialiasing(highest_antialiasing(counts));
    } else {
        aero::config::set_max_antialiasing(ultramodern::renderer::Antialiasing::None);
    }
    refresh_settings();
    init_hook(interface, device);
    ready = true;
}

void render(plume::RenderCommandList* commands, plume::RenderFramebuffer* framebuffer) {
    std::lock_guard lock(frontend_mutex);
    if (request == Request::Open) {
        recompui::config::set_tab(pending_mod_error.empty() ? "graphics" : "mods");
        recompui::config::open();
    } else if (request == Request::Close) {
        if (recompui::config::close()) recompui::hide_all_contexts();
    }
    request = Request::None;
    if (!pending_mod_error.empty()) {
        std::string message = std::move(pending_mod_error);
        pending_mod_error.clear();
        message += "\n\nDisable the incompatible package in Settings > Mods, then start AeroGauge again.";
        recompui::open_info_prompt("Unable to load mods", message, "OK", {},
                                   recompui::ButtonStyle::Tertiary);
    }
    const bool menu_open = capture.load();
    const bool started = ultramodern::is_game_started();
    const bool racing = started && update_modern_hud(menu_open);
    const bool coaching = started && update_flight_coach(menu_open);
    const bool measuring = update_perf_overlay();
    if (!started || menu_open || racing || coaching || measuring) draw_hook(commands, framebuffer);
    capture.store(recompui::is_context_capturing_input(), std::memory_order_release);
}

void deinitialize() {
    std::lock_guard lock(frontend_mutex);
    ready = false;
    capture.store(false, std::memory_order_release);
    destroy_flight_coach();
    destroy_modern_hud();
    destroy_perf_overlay();
    deinit_hook();
}
}

void enqueue(std::function<void()> action) {
    std::lock_guard lock(frontend_mutex);
    actions.push_back(std::move(action));
}

void toggle() {
    std::lock_guard lock(frontend_mutex);
    if (!ready) return;
    if (captures_input()) {
        request = Request::Close;
    } else {
        refresh_settings();
        capture.store(true, std::memory_order_release);
        request = Request::Open;
    }
}

void report_mod_load_error(const char* message) {
    std::lock_guard lock(frontend_mutex);
    pending_mod_error = message ? message : "The runtime could not load the enabled mod packages.";
    capture.store(true, std::memory_order_release);
    request = Request::Open;
}

void update() {
    std::lock_guard lock(frontend_mutex);
    auto pending = std::move(actions);
    actions.clear();
    for (auto& action : pending) action();
    tick_texture_packs();
    sync_flight_coach_lessons();
    recompui::apply_screen_keyboard_request(window);
}

void run_input_update(const std::function<void()>& update) {
    std::lock_guard lock(frontend_mutex);
    update();
}

void shutdown() {
    std::lock_guard lock(frontend_mutex);
    shutdown_texture_packs();
}

void attach(SDL_Window* value) {
    window = value;
    recompui::programconfig::set_program_name("AeroGauge Recompiled");
    recompui::programconfig::set_program_id(u8"AeroGaugeRecomp");
    recompui::register_primary_font("LatoLatin-Regular.ttf", "LatoLatin");
    recompui::register_extra_font("LatoLatin-Bold.ttf");
    recompui::register_extra_font("hud/AeroGaugeHud-Regular.ttf");
    recompui::register_extra_font("hud/AeroGaugeHud-Worn.ttf");
    recompui::register_launcher_init_callback([](recompui::LauncherMenu* launcher) {
        auto* options = launcher->init_game_options_menu(
            AERO_BRANCH(u8"aerogauge.us", u8"aerogauge.jp.rev_a"),
            AERO_BRANCH(aero::mods::game_id, aero::mods::japan_game_id), "AeroGauge", {},
            recompui::GameOptionsMenuLayout::Center);
        options->add_start_game_or_load_rom_option();
        options->add_setup_controls_option();
        options->add_option("Experience preset", open_experience_prompt);
        options->add_option("Settings", []() {
            recompui::update_game_mod_id(AERO_BRANCH(aero::mods::game_id, aero::mods::japan_game_id));
            recompui::config::set_tab("graphics");
            recompui::hide_all_contexts();
            recompui::config::open();
        });
        options->add_mods_option();
        options->add_exit_option();
    });
    create_settings();
    recompui::config::finalize();
    SDL_DisplayMode display{};
    if (SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(window), &display) == 0)
        set_display_refresh_rate(display.refresh_rate);
    RT64::SetRenderHooks(initialize, render, deinitialize);
    AERO_LOG_INFO("menu", "Settings: Escape / F10 / controller Back\n");
}

bool captures_input() { return capture.load(std::memory_order_acquire); }

bool handle_event(const SDL_Event& event) {
    std::lock_guard lock(frontend_mutex);
    if (event.type == SDL_KEYDOWN && !event.key.repeat &&
        (event.key.keysym.sym == SDLK_F11 ||
         (event.key.keysym.sym == SDLK_RETURN && (event.key.keysym.mod & KMOD_ALT)))) {
        toggle_fullscreen();
        return true;
    }
    if (event.type == SDL_KEYDOWN && !event.key.repeat && event.key.keysym.sym == SDLK_F3 &&
        (event.key.keysym.mod & (KMOD_CTRL | KMOD_ALT | KMOD_SHIFT | KMOD_GUI)) == 0 && ready) {
        step_perf_overlay();
        refresh_settings();
        return true;
    }
    const bool menu_toggle = (event.type == SDL_KEYDOWN && !event.key.repeat &&
                          (event.key.keysym.sym == SDLK_ESCAPE || event.key.keysym.sym == SDLK_F10 || event.key.keysym.sym == SDLK_AC_BACK)) ||
                         (event.type == SDL_CONTROLLERBUTTONDOWN && event.cbutton.button == SDL_CONTROLLER_BUTTON_BACK);
    if (menu_toggle && ready) {
        toggle();
        return true;
    }
    if (event.type == SDL_DROPFILE || event.type == SDL_DROPTEXT) {
        SDL_free(event.drop.file);
        return true;
    }
    if (event.type == SDL_CONTROLLERDEVICEADDED || event.type == SDL_CONTROLLERDEVICEREMOVED) {
        recompui::queue_event(event);
        return false;
    }
    if (!ready || !captures_input()) return false;
    recompui::queue_event(event);
    return true;
}

void apply_window_settings() {
#if defined(__ANDROID__)
    return;
#endif
    if (!window) return;
    const auto cfg = aero::config::current_graphics();
    const bool fullscreen = cfg.wm_option == ultramodern::renderer::WindowMode::Fullscreen;
    if (SDL_SetWindowFullscreen(window, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) != 0) {
        AERO_LOG_WARN("config", "fullscreen failed: %s\n", SDL_GetError());
        aero::config::update_saved_window_mode((SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP)
            ? ultramodern::renderer::WindowMode::Fullscreen : ultramodern::renderer::WindowMode::Windowed);
    }
    const auto size = aero::config::window_size();
    SDL_SetWindowSize(window, size.width, size.height);
}

void toggle_fullscreen() {
    std::lock_guard lock(frontend_mutex);
    if (!window) return;
    const bool fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP) == 0;
    if (SDL_SetWindowFullscreen(window, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) != 0) {
        AERO_LOG_WARN("config", "fullscreen failed: %s\n", SDL_GetError());
        return;
    }
    aero::config::update_saved_window_mode(fullscreen ? ultramodern::renderer::WindowMode::Fullscreen
                                                    : ultramodern::renderer::WindowMode::Windowed);
    refresh_settings();
}
}

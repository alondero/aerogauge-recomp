#include "aero_config.h"
#include "aero_audio.h"
#include "aero_paths.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>

#include "json/json.hpp"
#include "aero_log.h"

namespace {

constexpr const char* kGraphicsFile = "graphics.json";
constexpr const char* kEnhancementsFile = "enhancements.json";

constexpr int kDefaultWindowWidth = 1600;
constexpr int kDefaultWindowHeight = 900;

aero::config::WindowSize g_window_size{kDefaultWindowWidth, kDefaultWindowHeight};

std::string g_texture_pack;
std::string g_texture_dump;
std::mutex g_texture_mutex;

std::atomic_bool g_widescreen_fog_match{true};

std::atomic_bool g_widescreen_sky_match{true};

std::atomic<float> g_draw_distance_scale{100.0f};

std::atomic_bool g_full_track{true};
std::atomic_bool g_force_full_lod{false};

std::atomic_bool g_easy_turbo_boost{false}, g_easy_turbo_boost_player2{false};
std::atomic_int g_simulation_rate{aero::config::kRetailSimulationRate};
std::array<aero::haptics::Settings, 2> g_rumble;
constexpr const char* kRumbleKeys[] = {"rumble_player1", "rumble_player2"};

std::atomic_int g_master_volume{100};
std::atomic_bool g_master_muted{false};
std::string g_music_pack;
std::mutex g_music_pack_mutex;
std::atomic<ultramodern::renderer::Antialiasing> g_max_antialiasing{
    ultramodern::renderer::Antialiasing::MSAA8X};
constexpr int kMasterVolumeMin = 0;
constexpr int kMasterVolumeMax = 100;

int sanitize_simulation_rate(int rate) {
    return rate == 60 || rate == 120 ? rate : aero::config::kRetailSimulationRate;
}

int clamp_master_volume(int percent) {
    return std::clamp(percent, kMasterVolumeMin, kMasterVolumeMax);
}

aero::haptics::Settings clamp_rumble(aero::haptics::Settings settings) {
    settings.strength = std::clamp(settings.strength, 0, 100);
    settings.collision_strength = std::clamp(settings.collision_strength, 0, 100);
    settings.turbo_strength = std::clamp(settings.turbo_strength, 0, 100);
    return settings;
}
std::array<aero::gyro::Settings, 2> g_gyro{};

ultramodern::renderer::GraphicsConfig g_current_graphics{};

float clamp_draw_distance(float v) {
    if (!(v >= 0.0f)) return 1.0f;
    if (v == 0.0f) return 0.0f;
    if (v < 1.0f) return 1.0f;
    if (v > 10000.0f) return 10000.0f;
    return v;
}

aero::config::WindowSize clamp_window_size(aero::config::WindowSize size) {
    if (size.width < 320 || size.width > 7680 || size.height < 240 || size.height > 4320) {
        AERO_LOG_WARN("config", "window %dx%d out of range -- using %dx%d\n",
                     size.width, size.height, kDefaultWindowWidth, kDefaultWindowHeight);
        return {kDefaultWindowWidth, kDefaultWindowHeight};
    }
    return size;
}

template <typename T>
void from_or_default(const nlohmann::json& j, const char* key, T& out) {
    auto it = j.find(key);
    if (it == j.end()) return;
    try {
        T parsed = it->get<T>();
        if (nlohmann::json(parsed) != *it) {
            AERO_LOG_WARN("config", "%s: invalid value %s -- keeping default\n",
                         key, it->dump().c_str());
            return;
        }
        out = parsed;
    } catch (const nlohmann::json::exception&) {
        AERO_LOG_WARN("config", "%s: wrong type -- keeping default\n", key);
    }
}

nlohmann::json setting_json(AeroSetting setting, float value) {
    using aero::options::Kind;
    switch (aero::options::describe(setting).kind) {
        case Kind::Toggle: return value != 0.0f;
        case Kind::Whole: return int(value);
        case Kind::Choice: return aero::options::choice_name(setting, value);
        default: return value;
    }
}

std::optional<float> setting_from_json(AeroSetting setting, const nlohmann::json& value) {
    using aero::options::Kind;
    switch (aero::options::describe(setting).kind) {
        case Kind::Toggle: return value.is_boolean() ? std::optional(value.get<bool>() ? 1.0f : 0.0f) : std::nullopt;
        case Kind::Choice:
            return value.is_string() ? aero::options::parse(setting, value.get<std::string>()) : std::nullopt;
        default: return value.is_number() ? aero::options::sanitize(setting, value.get<float>()) : std::nullopt;
    }
}

void write_settings(nlohmann::json& document, aero::options::Store store) {
    for (int i = 0; i < AERO_SETTING_COUNT; ++i) {
        const auto setting = AeroSetting(i);
        const auto& description = aero::options::describe(setting);
        if (description.store == store) document[description.key] = setting_json(setting, aero::options::stored(setting));
    }
}

void read_settings(const nlohmann::json& document, aero::options::Store store) {
    for (int i = 0; i < AERO_SETTING_COUNT; ++i) {
        const auto setting = AeroSetting(i);
        const auto& description = aero::options::describe(setting);
        if (description.store != store) continue;
        const auto found = document.find(description.key);
        if (found == document.end()) continue;
        const auto value = setting_from_json(setting, *found);
        if (value) aero::options::store(setting, *value);
        else AERO_LOG_WARN("config", "%s: invalid value %s -- keeping default\n", description.key, found->dump().c_str());
    }
}

nlohmann::json graphics_config_json(const ultramodern::renderer::GraphicsConfig& c) {
    return nlohmann::json{
        {"res_option", c.res_option},
        {"wm_option", c.wm_option},
        {"hr_option", c.hr_option},
        {"api_option", c.api_option},
        {"ar_option", c.ar_option},
        {"msaa_option", c.msaa_option},
        {"rr_option", c.rr_option},
        {"hpfb_option", c.hpfb_option},
        {"rr_manual_value", c.rr_manual_value},
        {"ds_option", c.ds_option},
        {"developer_mode", c.developer_mode},
    };
}

nlohmann::json graphics_config_updates(const ultramodern::renderer::GraphicsConfig& before,
                                        const ultramodern::renderer::GraphicsConfig& cfg) {
    nlohmann::json updates = nlohmann::json::object();
    if (before.res_option != cfg.res_option) updates["res_option"] = cfg.res_option;
    if (before.wm_option != cfg.wm_option) updates["wm_option"] = cfg.wm_option;
    if (before.hr_option != cfg.hr_option) updates["hr_option"] = cfg.hr_option;
    if (before.api_option != cfg.api_option) updates["api_option"] = cfg.api_option;
    if (before.ar_option != cfg.ar_option) updates["ar_option"] = cfg.ar_option;
    if (before.msaa_option != cfg.msaa_option) updates["msaa_option"] = cfg.msaa_option;
    if (before.rr_option != cfg.rr_option) updates["rr_option"] = cfg.rr_option;
    if (before.hpfb_option != cfg.hpfb_option) updates["hpfb_option"] = cfg.hpfb_option;
    if (before.rr_manual_value != cfg.rr_manual_value) updates["rr_manual_value"] = cfg.rr_manual_value;
    if (before.ds_option != cfg.ds_option) updates["ds_option"] = cfg.ds_option;
    if (before.developer_mode != cfg.developer_mode) updates["developer_mode"] = cfg.developer_mode;
    return updates;
}

nlohmann::json to_json(const ultramodern::renderer::GraphicsConfig& c) {
    std::lock_guard<std::mutex> lock(g_texture_mutex);
    nlohmann::json result = graphics_config_json(c);
    result.update({
        {"window_width", g_window_size.width},
        {"window_height", g_window_size.height},
        {"texture_pack", g_texture_pack},
        {"texture_dump", g_texture_dump},
        {"widescreen_fog_match", g_widescreen_fog_match.load()},
        {"widescreen_sky_match", g_widescreen_sky_match.load()},
        {"draw_distance_scale", g_draw_distance_scale.load()},
        {"full_track", g_full_track.load()},
        {"force_full_lod", g_force_full_lod.load()},
    });
    write_settings(result, aero::options::Store::Graphics);
    return result;
}

void from_json(const nlohmann::json& j, ultramodern::renderer::GraphicsConfig& c) {
    std::lock_guard<std::mutex> lock(g_texture_mutex);
    from_or_default(j, "res_option", c.res_option);
    from_or_default(j, "wm_option", c.wm_option);
    from_or_default(j, "hr_option", c.hr_option);
    from_or_default(j, "api_option", c.api_option);
    from_or_default(j, "ar_option", c.ar_option);
    from_or_default(j, "msaa_option", c.msaa_option);
    from_or_default(j, "rr_option", c.rr_option);
    from_or_default(j, "hpfb_option", c.hpfb_option);
    from_or_default(j, "rr_manual_value", c.rr_manual_value);
    from_or_default(j, "ds_option", c.ds_option);
    from_or_default(j, "developer_mode", c.developer_mode);
    from_or_default(j, "window_width", g_window_size.width);
    from_or_default(j, "window_height", g_window_size.height);
    from_or_default(j, "texture_pack", g_texture_pack);
    from_or_default(j, "texture_dump", g_texture_dump);
    bool widescreen_fog_match = g_widescreen_fog_match.load();
    bool widescreen_sky_match = g_widescreen_sky_match.load();
    float draw_distance_scale = g_draw_distance_scale.load();
    bool full_track = g_full_track.load();
    bool force_full_lod = g_force_full_lod.load();
    from_or_default(j, "widescreen_fog_match", widescreen_fog_match);
    from_or_default(j, "widescreen_sky_match", widescreen_sky_match);
    from_or_default(j, "draw_distance_scale", draw_distance_scale);
    from_or_default(j, "full_track", full_track);
    from_or_default(j, "force_full_lod", force_full_lod);
    g_widescreen_fog_match.store(widescreen_fog_match);
    g_widescreen_sky_match.store(widescreen_sky_match);
    g_draw_distance_scale.store(clamp_draw_distance(draw_distance_scale));
    g_full_track.store(full_track);
    g_force_full_lod.store(force_full_lod);
    g_window_size = clamp_window_size(g_window_size);
    read_settings(j, aero::options::Store::Graphics);
}

enum class ReadResult { Missing, Ok, Unparseable };

ReadResult read_graphics_file(const std::filesystem::path& path,
                              ultramodern::renderer::GraphicsConfig& cfg) {
    std::ifstream in{path};
    if (!in.good()) return ReadResult::Missing;
    try {
        nlohmann::json j;
        in >> j;
        from_json(j, cfg);
        return ReadResult::Ok;
    } catch (const nlohmann::json::exception& e) {
        AERO_LOG_WARN("config", "%s unparseable (%s); using defaults IN MEMORY"
                     " -- file left untouched, fix or delete it\n",
                     path.string().c_str(), e.what());
        return ReadResult::Unparseable;
    }
}

std::filesystem::path graphics_json_path() {
    if (const char* p = std::getenv("AERO_GRAPHICS_CONFIG")) {
        return std::filesystem::path{p};
    }
    return aero::config::app_config_dir() / kGraphicsFile;
}

std::filesystem::path enhancements_json_path() {
    if (const char* p = std::getenv("AERO_ENHANCEMENTS_CONFIG")) {
        return std::filesystem::path{p};
    }
    return aero::config::app_config_dir() / kEnhancementsFile;
}

ReadResult read_enhancements_file(const std::filesystem::path& path, bool& easy_turbo, bool& player2) {
    g_gyro = {};
    std::ifstream in{path};
    if (!in.good()) return ReadResult::Missing;
    try {
        nlohmann::json j;
        in >> j;
        if (!j.is_object()) return ReadResult::Unparseable;
        from_or_default(j, "easy_turbo_boost", easy_turbo);
        from_or_default(j, "easy_turbo_boost_player2", player2);
        int simulation_rate = aero::config::kRetailSimulationRate;
        from_or_default(j, "simulation_rate", simulation_rate);
        g_simulation_rate.store(sanitize_simulation_rate(simulation_rate));
        for (int player = 0; player < 2; ++player) {
            auto it = j.find(kRumbleKeys[player]);
            if (it == j.end() || !it->is_object()) continue;
            auto& settings = g_rumble[player];
            from_or_default(*it, "strength", settings.strength);
            from_or_default(*it, "collision_enabled", settings.collision_enabled);
            from_or_default(*it, "collision_strength", settings.collision_strength);
            from_or_default(*it, "turbo_enabled", settings.turbo_enabled);
            from_or_default(*it, "turbo_strength", settings.turbo_strength);
            settings = clamp_rumble(settings);
        }
        for (int player = 0; player < 2; ++player) {
            const char* key = player == 0 ? "gyro_player1" : "gyro_player2";
            const auto it = j.find(key);
            if (it == j.end() || !it->is_object()) continue;
            auto& settings = g_gyro[player];
            from_or_default(*it, "enabled", settings.enabled);
            from_or_default(*it, "sensitivity", settings.sensitivity);
            from_or_default(*it, "dead_zone", settings.dead_zone);
            settings = aero::gyro::sanitize(settings);
        }
        int volume = g_master_volume.load();
        bool muted = g_master_muted.load();
        from_or_default(j, "master_volume", volume);
        from_or_default(j, "master_muted", muted);
        g_master_volume.store(clamp_master_volume(volume));
        g_master_muted.store(muted);
        read_settings(j, aero::options::Store::Enhancements);
        std::string music_pack;
        from_or_default(j, "music_pack", music_pack);
        std::lock_guard lock(g_music_pack_mutex);
        g_music_pack = std::move(music_pack);
        return ReadResult::Ok;
    } catch (const nlohmann::json::exception& e) {
        AERO_LOG_WARN("config", "%s unparseable (%s); using defaults IN MEMORY\n",
                     path.string().c_str(), e.what());
        return ReadResult::Unparseable;
    }
}

bool write_graphics_json(const std::filesystem::path& path, const nlohmann::json& j) {
    const std::string payload = j.dump(4) + "\n";
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out{path};
    if (!out.good()) {
        AERO_LOG_ERROR("config", "cannot write %s\n", path.string().c_str());
        return false;
    }
    out << payload;
    out.flush();
    if (!out.good()) {
        AERO_LOG_ERROR("config", "write to %s FAILED (disk full / permissions?)"
                     " -- settings may not persist\n", path.string().c_str());
        return false;
    }
    return true;
}


constexpr auto kWriteDebounce = std::chrono::milliseconds(250);
constexpr long kMaxDebounceMs = 60000;
constexpr auto kWriteRetryDelay = std::chrono::milliseconds(1000);

std::chrono::milliseconds write_debounce() {
    const char* v = std::getenv("AERO_CONFIG_WRITE_DEBOUNCE_MS");
    if (v == nullptr || v[0] == '\0') return kWriteDebounce;
    errno = 0;
    char* end = nullptr;
    const long ms = std::strtol(v, &end, 10);
    if (end == v || (end != nullptr && *end != '\0')) return kWriteDebounce;
    if (errno == ERANGE || ms < 0) return kWriteDebounce;
    return std::chrono::milliseconds{std::min<long>(ms, kMaxDebounceMs)};
}

struct PersistenceState {
    std::mutex mutex;
    std::condition_variable cv;
    bool worker_started = false;
    bool flush_requested = false;
    bool writing = false;
    std::chrono::steady_clock::time_point deadline;
    nlohmann::json graphics_updates = nlohmann::json::object();
    nlohmann::json enhancements_document;
    nlohmann::json base_document = nlohmann::json::object();
    uint64_t completed_writes = 0;
};

bool has_pending_work(const PersistenceState& state) {
    return !state.graphics_updates.empty() || !state.enhancements_document.is_null();
}

PersistenceState& persistence() {
    static PersistenceState* state = new PersistenceState();
    return *state;
}

nlohmann::json merge_graphics_updates(const nlohmann::json& updates,
                                      const nlohmann::json& fallback_base) {
    const std::filesystem::path path = graphics_json_path();
    nlohmann::json current;
    std::ifstream in{path};
    if (!in.good()) {
        current = fallback_base;
    } else {
        try {
            in >> current;
        } catch (const nlohmann::json::exception& e) {
            AERO_LOG_WARN("config", "%s unparseable (%s); leaving it untouched\n",
                         path.string().c_str(), e.what());
            return nlohmann::json();
        }
        if (!current.is_object()) {
            AERO_LOG_WARN("config", "%s is not a JSON object; leaving it untouched\n",
                         path.string().c_str());
            return nlohmann::json();
        }
    }
    for (auto it = updates.begin(); it != updates.end(); ++it) {
        current[it.key()] = it.value();
    }
    if (!write_graphics_json(path, current)) return nlohmann::json();
    return current;
}

uint64_t write_batch(const nlohmann::json& updates, const nlohmann::json& enhancements,
                     const nlohmann::json& base, nlohmann::json& written_base) {
    uint64_t writes = 0;
    if (!enhancements.is_null() &&
        write_graphics_json(enhancements_json_path(), enhancements)) {
        ++writes;
    }
    if (!updates.empty()) {
        written_base = merge_graphics_updates(updates, base);
        if (!written_base.is_null()) ++writes;
    }
    return writes;
}

void recover_worker(std::unique_lock<std::mutex>& lock, PersistenceState& state,
                    const char* what) {
    if (!lock.owns_lock()) lock.lock();
    state.writing = false;
    state.deadline = std::max(state.deadline,
                              std::chrono::steady_clock::now() + kWriteRetryDelay);
    AERO_LOG_ERROR("config", "background settings write failed (%s)"
                 " -- will retry; settings may not be current on disk\n", what);
    state.cv.notify_all();
}

void persistence_worker() {
    PersistenceState& state = persistence();
    std::unique_lock lock(state.mutex);
    for (;;) {
        try {
            state.cv.wait(lock, [&state] { return has_pending_work(state); });

            while (!state.flush_requested) {
                if (state.cv.wait_until(lock, state.deadline,
                                        [&state] { return state.flush_requested; })) {
                    break;
                }
                if (std::chrono::steady_clock::now() >= state.deadline) break;
            }

            state.flush_requested = false;
            nlohmann::json updates = std::move(state.graphics_updates);
            nlohmann::json enhancements = std::move(state.enhancements_document);
            const nlohmann::json base = state.base_document;
            state.graphics_updates = nlohmann::json::object();
            state.enhancements_document = nullptr;
            state.writing = true;
            lock.unlock();

            nlohmann::json written_base;
            const uint64_t writes = write_batch(updates, enhancements, base, written_base);

            lock.lock();
            if (!written_base.is_null()) state.base_document = std::move(written_base);
            state.completed_writes += writes;
            state.writing = false;
            state.cv.notify_all();
        } catch (const std::exception& e) {
            recover_worker(lock, state, e.what());
        } catch (...) {
            recover_worker(lock, state, "unknown error");
        }
    }
}

void start_worker(PersistenceState& state) {
    if (state.worker_started) return;
    try {
        std::thread(persistence_worker).detach();
        state.worker_started = true;
    } catch (const std::exception& e) {
        AERO_LOG_ERROR("config", "cannot start the settings writer (%s);"
                     " settings changes will not persist\n", e.what());
    }
}

void note_pending_change(PersistenceState& state) {
    state.deadline = std::chrono::steady_clock::now() + write_debounce();
    start_worker(state);
}

void queue_documents(const nlohmann::json& graphics_updates, nlohmann::json enhancements) {
    if (graphics_updates.empty() && enhancements.is_null()) return;
    PersistenceState& state = persistence();
    std::lock_guard lock(state.mutex);
    note_pending_change(state);
    for (auto it = graphics_updates.begin(); it != graphics_updates.end(); ++it) {
        state.graphics_updates[it.key()] = it.value();
    }
    if (!enhancements.is_null()) state.enhancements_document = std::move(enhancements);
    state.cv.notify_all();
}

void queue_graphics_updates(const nlohmann::json& updates) { queue_documents(updates, nullptr); }

void queue_enhancements_document(nlohmann::json document) {
    queue_documents(nlohmann::json::object(), std::move(document));
}

nlohmann::json enhancements_json(bool easy_turbo) {
    nlohmann::json result{{"easy_turbo_boost", easy_turbo}, {"easy_turbo_boost_player2", g_easy_turbo_boost_player2.load()}};
    result["simulation_rate"] = g_simulation_rate.load();
    result["master_volume"] = g_master_volume.load();
    result["master_muted"] = g_master_muted.load();
    for (int player = 0; player < 2; ++player) {
        const auto& settings = g_rumble[player];
        result[kRumbleKeys[player]] = {{"strength", settings.strength},
            {"collision_enabled", settings.collision_enabled},
            {"collision_strength", settings.collision_strength},
            {"turbo_enabled", settings.turbo_enabled},
            {"turbo_strength", settings.turbo_strength}};
    }
    for (int player = 0; player < 2; ++player) {
        const auto& settings = g_gyro[player];
        result[player == 0 ? "gyro_player1" : "gyro_player2"] = {
            {"enabled", settings.enabled}, {"sensitivity", settings.sensitivity}, {"dead_zone", settings.dead_zone}};
    }
    write_settings(result, aero::options::Store::Enhancements);
    std::lock_guard lock(g_music_pack_mutex);
    result["music_pack"] = g_music_pack;
    return result;
}

void write_enhancements(bool easy_turbo) {
    write_graphics_json(enhancements_json_path(), enhancements_json(easy_turbo));
}

void save_enhancements(bool easy_turbo) {
    queue_enhancements_document(enhancements_json(easy_turbo));
}

struct RunValues {
    bool full_track;
    float draw_distance;
    bool force_full_lod;
    int simulation_rate;
};

const RunValues* run_values() {
    static constexpr RunValues authentic{false, 1.0f, false, aero::config::kRetailSimulationRate};
    static constexpr RunValues modern{true, 100.0f, true, 60};
    switch (aero::options::run_preset()) {
        case aero::options::RunPreset::Authentic: return &authentic;
        case aero::options::RunPreset::Modern: return &modern;
        default: return nullptr;
    }
}

bool authentic_run() { return aero::options::run_preset() == aero::options::RunPreset::Authentic; }

void write_graphics_document(const ultramodern::renderer::GraphicsConfig& cfg) {
    aero::config::flush_config_writes();
    const nlohmann::json document = to_json(cfg);
    write_graphics_json(graphics_json_path(), document);
    PersistenceState& state = persistence();
    std::lock_guard lock(state.mutex);
    state.base_document = document;
}

}

namespace aero {
namespace config {

std::filesystem::path app_config_dir() {
    return aero::paths::app_data_dir();
}

ultramodern::renderer::GraphicsConfig default_graphics_config() {
    ultramodern::renderer::GraphicsConfig cfg{};
    cfg.res_option = ultramodern::renderer::Resolution::Auto;
    cfg.wm_option = ultramodern::renderer::WindowMode::Windowed;
    cfg.hr_option = ultramodern::renderer::HUDRatioMode::Clamp16x9;
    cfg.api_option = ultramodern::renderer::GraphicsApi::Auto;
    cfg.ar_option = ultramodern::renderer::AspectRatio::Expand;
    cfg.msaa_option = ultramodern::renderer::Antialiasing::MSAA2X;
    cfg.rr_option = ultramodern::renderer::RefreshRate::Display;
    cfg.hpfb_option = ultramodern::renderer::HighPrecisionFramebuffer::Auto;
    cfg.rr_manual_value = 60;
    cfg.ds_option = 1;
    cfg.developer_mode = false;
#if defined(__ANDROID__)
    cfg.res_option = ultramodern::renderer::Resolution::Original;
    cfg.wm_option = ultramodern::renderer::WindowMode::Fullscreen;
    cfg.api_option = ultramodern::renderer::GraphicsApi::Vulkan;
    cfg.msaa_option = ultramodern::renderer::Antialiasing::None;
    cfg.rr_option = ultramodern::renderer::RefreshRate::Original;
#endif
    return cfg;
}


std::string graphics_summary(const ultramodern::renderer::GraphicsConfig& cfg) {
    nlohmann::json summary = graphics_config_json(cfg);
    summary["draw_distance_scale"] = draw_distance_scale();
    summary["full_track"] = full_track();
    summary["force_full_lod"] = force_full_lod();
    return summary.dump();
}

ultramodern::renderer::GraphicsConfig load_and_apply_graphics() {
    ultramodern::renderer::GraphicsConfig cfg = default_graphics_config();
    aero::options::reset();
    const std::filesystem::path path = graphics_json_path();
    const ReadResult r = read_graphics_file(path, cfg);

    g_current_graphics = cfg;
    ultramodern::renderer::set_graphics_config(effective_graphics());
    if (r != ReadResult::Unparseable) {
        write_graphics_document(cfg);
    }
    AERO_LOG_INFO("config", "graphics config: %s\n", path.string().c_str());

    bool easy_turbo = false, player2_turbo = false;
    g_rumble = {};
    const std::filesystem::path enhancements_path = enhancements_json_path();
    const ReadResult enhancements_result = read_enhancements_file(enhancements_path, easy_turbo, player2_turbo);
    g_easy_turbo_boost.store(easy_turbo);
    g_easy_turbo_boost_player2.store(player2_turbo);
    if (enhancements_result != ReadResult::Unparseable) write_enhancements(easy_turbo);
    aero::audio::set_master_gain(master_gain());
    AERO_LOG_INFO("config", "enhancements config: %s\n", enhancements_path.string().c_str());
    return cfg;
}

ultramodern::renderer::GraphicsConfig current_graphics() {
    return g_current_graphics;
}

void apply_graphics(const ultramodern::renderer::GraphicsConfig& cfg, bool apply_live) {
    const auto before = g_current_graphics;
    g_current_graphics = cfg;
    if (apply_live) ultramodern::renderer::set_graphics_config(effective_graphics());
    queue_graphics_updates(graphics_config_updates(before, cfg));
}

void apply_graphics_settings(const ultramodern::renderer::GraphicsConfig& cfg,
                             WindowSize size,
                             std::string texture_pack,
                             std::string texture_dump,
                             bool apply_live,
                             std::optional<bool> force_full_lod) {
    const auto before = g_current_graphics;
    g_current_graphics = cfg;

    nlohmann::json updates = graphics_config_updates(before, cfg);

    const auto clamped_size = clamp_window_size(size);
    {
        std::lock_guard<std::mutex> lock(g_texture_mutex);
        if (g_window_size.width != clamped_size.width)
            updates["window_width"] = clamped_size.width;
        if (g_window_size.height != clamped_size.height)
            updates["window_height"] = clamped_size.height;
        g_window_size = clamped_size;

        if (!std::getenv("AERO_TEXTURE_PACK") && g_texture_pack != texture_pack) {
            g_texture_pack = std::move(texture_pack);
            updates["texture_pack"] = g_texture_pack;
        }
        if (!std::getenv("AERO_TEXTURE_DUMP") && g_texture_dump != texture_dump) {
            g_texture_dump = std::move(texture_dump);
            updates["texture_dump"] = g_texture_dump;
        }
    }

    if (force_full_lod && std::getenv("AERO_FORCE_FULL_LOD") == nullptr &&
        g_force_full_lod.load() != *force_full_lod) {
        g_force_full_lod.store(*force_full_lod);
        updates["force_full_lod"] = *force_full_lod;
    }

    if (apply_live) ultramodern::renderer::set_graphics_config(effective_graphics());
    queue_graphics_updates(updates);
}

void update_saved_window_mode(ultramodern::renderer::WindowMode wm) {
    g_current_graphics.wm_option = wm;
    queue_graphics_updates({{"wm_option", wm}});
}

void flush_config_writes() {
    PersistenceState& state = persistence();
    std::unique_lock lock(state.mutex);
    if (!has_pending_work(state) && !state.writing) return;
    if (!state.worker_started) {
        const nlohmann::json updates = std::move(state.graphics_updates);
        const nlohmann::json enhancements = std::move(state.enhancements_document);
        const nlohmann::json base = state.base_document;
        state.graphics_updates = nlohmann::json::object();
        state.enhancements_document = nullptr;
        nlohmann::json written_base;
        uint64_t writes = 0;
        try {
            writes = write_batch(updates, enhancements, base, written_base);
        } catch (const std::exception& e) {
            AERO_LOG_ERROR("config", "inline settings write failed (%s)\n", e.what());
        }
        if (!written_base.is_null()) state.base_document = std::move(written_base);
        state.completed_writes += writes;
        return;
    }
    state.flush_requested = true;
    state.cv.notify_all();
    state.cv.wait(lock, [&state] { return !has_pending_work(state) && !state.writing; });
    state.flush_requested = false;
}

uint64_t config_write_count() {
    PersistenceState& state = persistence();
    std::lock_guard lock(state.mutex);
    return state.completed_writes;
}

WindowSize window_size() {
    return g_window_size;
}

void set_window_size(WindowSize size) {
    g_window_size = clamp_window_size(size);
    queue_graphics_updates({
        {"window_width", g_window_size.width},
        {"window_height", g_window_size.height},
    });
}

static std::string path_from_env_or(const char* env, const std::string& fallback) {
    if (const char* v = std::getenv(env)) {
        return v;
    }
    return fallback;
}

std::string texture_pack_path() {
    std::lock_guard<std::mutex> lock(g_texture_mutex);
    return path_from_env_or("AERO_TEXTURE_PACK", g_texture_pack);
}

std::string texture_dump_dir() {
    std::lock_guard<std::mutex> lock(g_texture_mutex);
    return path_from_env_or("AERO_TEXTURE_DUMP", g_texture_dump);
}

void set_texture_pack_path(std::string path) {
    {
        std::lock_guard<std::mutex> lock(g_texture_mutex);
        g_texture_pack = std::move(path);
    }
    queue_graphics_updates({{"texture_pack", texture_pack_path()}});
}

void set_texture_dump_dir(std::string path) {
    {
        std::lock_guard<std::mutex> lock(g_texture_mutex);
        g_texture_dump = std::move(path);
    }
    queue_graphics_updates({{"texture_dump", texture_dump_dir()}});
}

bool widescreen_fog_match() {
    if (const char* v = std::getenv("AERO_FOG_MATCH_1P")) {
        return v[0] == '1';
    }
    return g_widescreen_fog_match.load();
}

void set_widescreen_fog_match(bool enabled) {
    g_widescreen_fog_match.store(enabled);
    queue_graphics_updates({{"widescreen_fog_match", enabled}});
}

float draw_distance_scale() {
    if (const char* v = std::getenv("AERO_DRAW_DISTANCE_SCALE")) {
        return clamp_draw_distance(std::strtof(v, nullptr));
    }
    if (const RunValues* run = run_values()) return run->draw_distance;
    return g_draw_distance_scale.load();
}

void set_draw_distance_scale(float scale) {
    const float clamped = clamp_draw_distance(scale);
    g_draw_distance_scale.store(clamped);
    queue_graphics_updates({{"draw_distance_scale", clamped}});
}

bool full_track() {
    if (const char* v = std::getenv("AERO_FULL_TRACK")) {
        return v[0] == '1';
    }
    if (const RunValues* run = run_values()) return run->full_track;
    return g_full_track.load();
}

void set_full_track(bool enabled) {
    g_full_track.store(enabled);
    queue_graphics_updates({{"full_track", enabled}});
}

bool force_full_lod() {
    if (const char* v = std::getenv("AERO_FORCE_FULL_LOD")) {
        return v[0] == '1';
    }
    if (const RunValues* run = run_values()) return run->force_full_lod;
    return g_force_full_lod.load();
}

void set_force_full_lod(bool enabled) {
    g_force_full_lod.store(enabled);
    queue_graphics_updates({{"force_full_lod", enabled}});
}

extern "C" int aero_force_full_lod_enabled(void) {
    return force_full_lod();
}

bool easy_turbo_boost() {
    static const int env_override = []() {
        const char* v = std::getenv("AERO_EASY_TURBO");
        if (v == nullptr || v[0] == '\0') return -1;
        return v[0] == '1' ? 1 : 0;
    }();
    if (env_override >= 0) return env_override != 0;
    return !authentic_run() && g_easy_turbo_boost.load();
}

void set_easy_turbo_boost(bool enabled) {
    g_easy_turbo_boost.store(enabled);
    save_enhancements(enabled);
}

bool easy_turbo_boost_player2() {
    static const int env_override = []() {
        const char* value = std::getenv("AERO_EASY_TURBO_P2");
        if (value == nullptr || value[0] == '\0') return -1;
        return value[0] == '1' ? 1 : 0;
    }();
    if (env_override >= 0) return env_override != 0;
    return !authentic_run() && g_easy_turbo_boost_player2.load();
}

gyro::Settings gyro_settings(int player) {
    return player >= 0 && player < 2 ? g_gyro[player] : gyro::Settings{};
}

void set_gyro_settings(int player, gyro::Settings settings) {
    if (player < 0 || player >= 2) return;
    g_gyro[player] = gyro::sanitize(settings);
    save_enhancements(g_easy_turbo_boost.load());
}

void set_easy_turbo_boost_player2(bool enabled) {
    g_easy_turbo_boost_player2.store(enabled);
    save_enhancements(g_easy_turbo_boost.load());
}

int simulation_rate() {
    static const int env_override = []() {
        const char* value = std::getenv("AERO_SIM_RATE");
        if (value == nullptr || value[0] == '\0') return 0;
        return sanitize_simulation_rate(std::atoi(value));
    }();
    if (env_override != 0) return env_override;
    if (const RunValues* run = run_values()) return run->simulation_rate;
    return g_simulation_rate.load();
}

void set_simulation_rate(int rate) {
    g_simulation_rate.store(sanitize_simulation_rate(rate));
    save_enhancements(g_easy_turbo_boost.load());
}

extern "C" int aero_sim_steps_per_frame(void) {
    return simulation_rate() / kRetailSimulationRate;
}

haptics::Settings rumble_settings(int player) {
    return player >= 0 && player < 2 ? g_rumble[player] : haptics::Settings{.strength = 0};
}

void set_rumble_settings(int player, haptics::Settings settings) {
    if (player < 0 || player >= 2) return;
    g_rumble[player] = clamp_rumble(settings);
    save_enhancements(g_easy_turbo_boost.load());
}

int master_volume() {
    if (const char* value = std::getenv("AERO_MASTER_VOLUME")) {
        if (value[0] != '\0') {
            char* end = nullptr;
            const long parsed = std::strtol(value, &end, 10);
            if (end != value) {
                return clamp_master_volume(static_cast<int>(parsed));
            }
        }
    }
    return g_master_volume.load();
}

bool master_muted() {
    return g_master_muted.load();
}

float master_gain() {
    if (master_muted()) return 0.0f;
    return static_cast<float>(master_volume()) / 100.0f;
}

void set_master_volume(int percent) {
    g_master_volume.store(clamp_master_volume(percent));
    aero::audio::set_master_gain(master_gain());
    save_enhancements(g_easy_turbo_boost.load());
}

void set_master_muted(bool muted) {
    g_master_muted.store(muted);
    aero::audio::set_master_gain(master_gain());
    save_enhancements(g_easy_turbo_boost.load());
}

extern "C" int aero_easy_turbo_enabled_for_player(int player) {
    return player == 0 ? easy_turbo_boost() : player == 1 ? easy_turbo_boost_player2() : false;
}

extern "C" int aero_easy_turbo_enabled(void) {
    return easy_turbo_boost() ? 1 : 0;
}

bool harness_log() {
    static const bool enabled = []() {
        const char* v = std::getenv("AERO_HARNESS_LOG");
        return v != nullptr && v[0] == '1';
    }();
    return enabled;
}

std::FILE* open_frame_log(const char* suffix) {
    const char* p = std::getenv("AERO_FRAME_LOG");
    if (p == nullptr || p[0] == '\0') return nullptr;
    std::string path = p;
    if (suffix != nullptr && suffix[0] != '\0') path += suffix;
    return std::fopen(path.c_str(), "w");
}

bool widescreen_sky_match() {
    if (const char* v = std::getenv("AERO_SKY_MATCH_1P")) {
        return v[0] == '1';
    }
    return g_widescreen_sky_match.load();
}

void set_widescreen_sky_match(bool enabled) {
    g_widescreen_sky_match.store(enabled);
    queue_graphics_updates({{"widescreen_sky_match", enabled}});
}

void set_setting(AeroSetting setting, float value) {
    if (!aero::options::store(setting, value)) return;
    const auto& description = aero::options::describe(setting);
    if (description.store == aero::options::Store::Enhancements) {
        save_enhancements(g_easy_turbo_boost.load());
    } else {
        queue_graphics_updates({{description.key, setting_json(setting, aero::options::stored(setting))}});
    }
}

std::string music_pack() {
    if (const char* value = std::getenv("AERO_MUSIC_PACK")) return value;
    if (authentic_run()) return {};
    std::lock_guard lock(g_music_pack_mutex);
    return g_music_pack;
}

void set_music_pack(std::string id) {
    {
        std::lock_guard lock(g_music_pack_mutex);
        g_music_pack = std::move(id);
    }
    save_enhancements(g_easy_turbo_boost.load());
}

void set_max_antialiasing(ultramodern::renderer::Antialiasing maximum) {
    g_max_antialiasing.store(maximum);
    if (aero::options::run_preset() == aero::options::RunPreset::None) return;
    ultramodern::renderer::set_graphics_config(effective_graphics());
}

ultramodern::renderer::Antialiasing max_antialiasing() { return g_max_antialiasing.load(); }

ExperienceState experience_state() {
    ExperienceState state{g_current_graphics, g_full_track.load(), g_draw_distance_scale.load(),
                          g_force_full_lod.load(), g_simulation_rate.load(), g_easy_turbo_boost.load(),
                          g_easy_turbo_boost_player2.load(), {}, {}};
    for (int i = 0; i < AERO_SETTING_COUNT; ++i) state.settings[i] = aero::options::stored(AeroSetting(i));
    std::lock_guard lock(g_music_pack_mutex);
    state.music_pack = g_music_pack;
    return state;
}

void apply_experience_state(const ExperienceState& state) {
    nlohmann::json updates = graphics_config_updates(g_current_graphics, state.graphics);
    g_current_graphics = state.graphics;
    g_full_track.store(state.full_track);
    g_draw_distance_scale.store(clamp_draw_distance(state.draw_distance_scale));
    g_force_full_lod.store(state.force_full_lod);
    g_simulation_rate.store(sanitize_simulation_rate(state.simulation_rate));
    g_easy_turbo_boost.store(state.easy_turbo);
    g_easy_turbo_boost_player2.store(state.easy_turbo_player2);
    for (int i = 0; i < AERO_SETTING_COUNT; ++i) aero::options::store(AeroSetting(i), state.settings[i]);
    {
        std::lock_guard lock(g_music_pack_mutex);
        g_music_pack = state.music_pack;
    }
    updates["full_track"] = g_full_track.load();
    updates["draw_distance_scale"] = g_draw_distance_scale.load();
    updates["force_full_lod"] = g_force_full_lod.load();
    write_settings(updates, aero::options::Store::Graphics);
    ultramodern::renderer::set_graphics_config(effective_graphics());
    queue_documents(updates, enhancements_json(state.easy_turbo));
}

ultramodern::renderer::GraphicsConfig effective_graphics() {
    const auto run = aero::options::run_preset();
    if (run == aero::options::RunPreset::None) return g_current_graphics;
    ExperienceState state{};
    state.graphics = g_current_graphics;
    return with_preset(state, run == aero::options::RunPreset::Authentic ? ExperiencePreset::Authentic1997
                                                                         : ExperiencePreset::Modern2026,
                       g_max_antialiasing.load()).graphics;
}

}
}

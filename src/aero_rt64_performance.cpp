#define HLSL_CPU
#include "aero_rt64_performance.h"

#include <algorithm>
#include <cmath>
#include <mutex>

#include "hle/rt64_application.h"
#include "render/rt64_texture_cache.h"
#include "rhi/rt64_render_hooks.h"

#include "aero_audio.h"
#include "aero_drs.h"
#include "aero_perf_telemetry.h"
#include "aero_race_layout.h"
#include "aero_settings.h"
#include "aero_sim_rate.h"

namespace aero::rt64_performance {
namespace {

constexpr uint32_t kFrameWidth = 320;
constexpr uint32_t kFrameHeight = 240;
constexpr uint32_t kDefaultRate = 60;
constexpr int kDetailInterval = 6;

std::mutex g_mutex;
RT64::Application* g_application = nullptr;
aero::drs::Controller g_controller;
Scene g_scene = Scene::Other;
float g_applied_limit = 1.0f;
int g_refreshes = 0;
aero::perf::Renderer g_renderer;

uint32_t display_rate(RT64::SharedQueueResources& shared) {
    std::lock_guard lock(shared.configurationMutex);
    return shared.targetRate > 0 ? shared.targetRate : kDefaultRate;
}

uint32_t target_rate(RT64::SharedQueueResources& shared) {
    switch (aero_setting_int(AERO_SETTING_DRS_TARGET_FPS)) {
        case DRS_TARGET_60: return 60;
        case DRS_TARGET_120: return 120;
        case DRS_TARGET_MANUAL: return uint32_t(aero_setting_int(AERO_SETTING_DRS_MANUAL_FPS));
        default: return display_rate(shared);
    }
}

aero::drs::Limits current_limits(RT64::SharedQueueResources& shared) {
    const float minimum = aero_setting(AERO_SETTING_DRS_MIN_SCALE);
    return {1000.0 / target_rate(shared), minimum, std::max(aero_setting(AERO_SETTING_DRS_MAX_SCALE), minimum)};
}

bool is_dynamic() { return aero_setting_int(AERO_SETTING_DRS_ENABLED) != 0; }

void apply_scale(RT64::SharedQueueResources& shared, float scale, float limit) {
    if (shared.dynamicResolutionScale == scale && g_applied_limit == limit) return;
    g_applied_limit = limit;
    shared.setDynamicResolution(scale, limit);
}

void on_frame(double total_ms, double gpu_ms) {
    aero::perf::telemetry().add_render(total_ms, gpu_ms);
    if (!is_dynamic()) return;
    std::lock_guard lock(g_mutex);
    if (g_application == nullptr || g_scene != Scene::Racing) return;
    auto& shared = *g_application->sharedQueueResources;
    const auto limits = current_limits(shared);
    apply_scale(shared, g_controller.observe({total_ms, gpu_ms}, limits), limits.maximum);
}

void on_present() { aero::perf::telemetry().add_present(aero::perf::Clock::now()); }

void follow_scene(RT64::SharedQueueResources& shared, Scene scene) {
    g_scene = scene;
    if (is_dynamic() && scene == Scene::Racing) return;
    if (is_dynamic() && scene == Scene::Paused) {
        g_controller.hold();
        return;
    }
    g_controller.reset();
    apply_scale(shared, 1.0f, is_dynamic() ? current_limits(shared).maximum : 1.0f);
}

void read_queues(RT64::Application& application) {
    constexpr uint64_t kMebibyte = 1024 * 1024;
    auto& shaders = *application.rasterShaderCache;
    auto& textures = *application.textureCache;
    {
        std::lock_guard lock(shaders.descQueueMutex);
        g_renderer.shaders_queued = uint32_t(shaders.descQueue.size()) + uint32_t(shaders.prewarmQueue.size()) +
                                    uint32_t(shaders.descQueueActiveCount);
    }
    {
        std::lock_guard lock(shaders.GPUShadersMutex);
        g_renderer.shaders_ready = uint32_t(shaders.GPUShaders.size());
    }
    {
        std::lock_guard lock(textures.streamDescStackMutex);
        g_renderer.textures_queued =
            uint32_t(textures.streamDescStack.size()) + uint32_t(textures.streamDescStackActiveCount);
    }
    uint64_t used = 0;
    uint64_t cached = 0;
    uint64_t maximum = 0;
    textures.getReplacementPoolStats(used, cached, maximum);
    g_renderer.textures_mib = uint32_t(used / kMebibyte);
    g_renderer.texture_pool_mib = uint32_t(maximum / kMebibyte);
}

void read_resolution(RT64::SharedQueueResources& shared) {
    std::lock_guard lock(shared.configurationMutex);
    const float scale_x = shared.resolutionScale.x;
    const float scale_y = shared.resolutionScale.y;
    g_renderer.width = uint32_t(std::lround(kFrameWidth * scale_x));
    g_renderer.height = uint32_t(std::lround(kFrameHeight * scale_y));
    g_renderer.scale = scale_y;
    g_renderer.dynamic_scale = shared.dynamicResolutionScale;
}

}

void attach(RT64::Application* application) {
    std::lock_guard lock(g_mutex);
    g_application = application;
    g_controller.reset();
    g_applied_limit = 1.0f;
    g_renderer = {};
    g_renderer.backend =
        application->chosenGraphicsAPI == RT64::UserConfiguration::GraphicsAPI::D3D12 ? "D3D12" : "VULKAN";
    RT64::SetRenderTimingHooks(on_frame, on_present);
}

void detach() {
    RT64::SetRenderTimingHooks(nullptr, nullptr);
    std::lock_guard lock(g_mutex);
    g_application = nullptr;
}

void refresh(RT64::Application* application, Scene scene, uint32_t framebuffer) {
    aero::perf::telemetry().add_refresh(aero::perf::Clock::now(), framebuffer);
    std::lock_guard lock(g_mutex);
    follow_scene(*application->sharedQueueResources, scene);
    if (aero_setting_int(AERO_SETTING_PERF_OVERLAY) == PERF_OVERLAY_OFF) return;
    if (g_refreshes++ % kDetailInterval == 0) read_queues(*application);
    read_resolution(*application->sharedQueueResources);
    g_renderer.is_dynamic = is_dynamic();
    g_renderer.audio_rebuffers = aero::audio::playback_rebuffers();
    g_renderer.simulation_hz = uint32_t(std::lround(aero_sim_rate()));
    aero::perf::telemetry().set_renderer(g_renderer);
}

}

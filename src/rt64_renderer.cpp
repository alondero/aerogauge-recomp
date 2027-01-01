
#define HLSL_CPU
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "hle/rt64_application.h"
#include "hle/rt64_state.h"
#include "render/rt64_texture_cache.h"

#include "ultramodern/ultramodern.hpp"
#include "ultramodern/config.hpp"
#include "ultramodern/renderer_context.hpp"

#include "aero_rt64.h"
#include "aero_rt64_performance.h"
#include "aero_config.h"
#include "aero_filtering.h"
#include "aero_scene_effects.h"
#include "aero_mods.h"
#include "aero_guest_globals.h"
#include "aero_race_layout.h"
#include "aero_race_pacing.h"
#include "aero_render_health.h"
#include "aero_render_workers.h"
#include "aero_hud_widescreen.h"
#include "aero_paths.h"
#include "aero_race_options.h"
#include "aero_shadow_depth.h"
#include "aero_version.h"
#include "aero_log.h"
#if defined(__ANDROID__)
#include "android/aero_android.h"
#endif


namespace {

uint8_t DMEM[0x1000];
uint8_t IMEM[0x1000];

uint32_t MI_INTR_REG = 0;
uint32_t DPC_START_REG = 0;
uint32_t DPC_END_REG = 0;
uint32_t DPC_CURRENT_REG = 0;
uint32_t DPC_STATUS_REG = 0;
uint32_t DPC_CLOCK_REG = 0;
uint32_t DPC_BUFBUSY_REG = 0;
uint32_t DPC_PIPEBUSY_REG = 0;
uint32_t DPC_TMEM_REG = 0;

void dummy_check_interrupts() {}

std::optional<std::filesystem::path> path_from_utf8(const std::string& path, const char* setting) {
    auto converted = aero::paths::from_utf8(path);
    if (!converted) {
        AERO_LOG_ERROR("rt64", "ignoring %s: path cannot be converted from UTF-8\n", setting);
    }
    return converted;
}

std::atomic<RT64::Application*> g_aero_active_app{nullptr};

RT64::UserConfiguration::AspectRatio to_rt64(ultramodern::renderer::AspectRatio option) {
    switch (option) {
        case ultramodern::renderer::AspectRatio::Original:    return RT64::UserConfiguration::AspectRatio::Original;
        case ultramodern::renderer::AspectRatio::Expand:      return RT64::UserConfiguration::AspectRatio::Expand;
        case ultramodern::renderer::AspectRatio::Manual:      return RT64::UserConfiguration::AspectRatio::Manual;
        case ultramodern::renderer::AspectRatio::OptionCount: return RT64::UserConfiguration::AspectRatio::OptionCount;
    }
    return RT64::UserConfiguration::AspectRatio::Original;
}

RT64::UserConfiguration::Antialiasing to_rt64(ultramodern::renderer::Antialiasing option) {
    switch (option) {
        case ultramodern::renderer::Antialiasing::None:        return RT64::UserConfiguration::Antialiasing::None;
        case ultramodern::renderer::Antialiasing::MSAA2X:      return RT64::UserConfiguration::Antialiasing::MSAA2X;
        case ultramodern::renderer::Antialiasing::MSAA4X:      return RT64::UserConfiguration::Antialiasing::MSAA4X;
        case ultramodern::renderer::Antialiasing::MSAA8X:      return RT64::UserConfiguration::Antialiasing::MSAA8X;
        case ultramodern::renderer::Antialiasing::OptionCount: return RT64::UserConfiguration::Antialiasing::OptionCount;
    }
    return RT64::UserConfiguration::Antialiasing::None;
}

RT64::UserConfiguration::RefreshRate to_rt64(ultramodern::renderer::RefreshRate option) {
    switch (option) {
        case ultramodern::renderer::RefreshRate::Original:    return RT64::UserConfiguration::RefreshRate::Original;
        case ultramodern::renderer::RefreshRate::Display:     return RT64::UserConfiguration::RefreshRate::Display;
        case ultramodern::renderer::RefreshRate::Manual:      return RT64::UserConfiguration::RefreshRate::Manual;
        case ultramodern::renderer::RefreshRate::OptionCount: return RT64::UserConfiguration::RefreshRate::OptionCount;
    }
    return RT64::UserConfiguration::RefreshRate::Original;
}

RT64::UserConfiguration::InternalColorFormat to_rt64(ultramodern::renderer::HighPrecisionFramebuffer option) {
    switch (option) {
        case ultramodern::renderer::HighPrecisionFramebuffer::Off:         return RT64::UserConfiguration::InternalColorFormat::Standard;
        case ultramodern::renderer::HighPrecisionFramebuffer::On:          return RT64::UserConfiguration::InternalColorFormat::High;
        case ultramodern::renderer::HighPrecisionFramebuffer::Auto:        return RT64::UserConfiguration::InternalColorFormat::Automatic;
        case ultramodern::renderer::HighPrecisionFramebuffer::OptionCount: return RT64::UserConfiguration::InternalColorFormat::OptionCount;
    }
    return RT64::UserConfiguration::InternalColorFormat::Automatic;
}

void set_application_user_config(RT64::Application* application, const ultramodern::renderer::GraphicsConfig& config) {
    switch (config.res_option) {
        default:
        case ultramodern::renderer::Resolution::Auto:
            application->userConfig.resolution = RT64::UserConfiguration::Resolution::WindowIntegerScale;
            application->userConfig.downsampleMultiplier = 1;
            break;
        case ultramodern::renderer::Resolution::Original:
            application->userConfig.resolution = RT64::UserConfiguration::Resolution::Manual;
            application->userConfig.resolutionMultiplier = std::max(config.ds_option, 1);
            application->userConfig.downsampleMultiplier = std::max(config.ds_option, 1);
            break;
        case ultramodern::renderer::Resolution::Original2x:
            application->userConfig.resolution = RT64::UserConfiguration::Resolution::Manual;
            application->userConfig.resolutionMultiplier = 2.0 * std::max(config.ds_option, 1);
            application->userConfig.downsampleMultiplier = std::max(config.ds_option, 1);
            break;
    }

    switch (config.hr_option) {
        default:
        case ultramodern::renderer::HUDRatioMode::Original:
            application->userConfig.extAspectRatio = RT64::UserConfiguration::AspectRatio::Original;
            break;
        case ultramodern::renderer::HUDRatioMode::Clamp16x9:
            application->userConfig.extAspectRatio = RT64::UserConfiguration::AspectRatio::Manual;
            application->userConfig.extAspectTarget = 16.0 / 9.0;
            break;
        case ultramodern::renderer::HUDRatioMode::Full:
            application->userConfig.extAspectRatio = RT64::UserConfiguration::AspectRatio::Expand;
            break;
    }

    application->userConfig.aspectRatio = to_rt64(config.ar_option);
    application->userConfig.antialiasing = to_rt64(config.msaa_option);
    application->userConfig.refreshRate = to_rt64(config.rr_option);
    application->userConfig.refreshRateTarget = config.rr_manual_value;
    application->userConfig.internalColorFormat = to_rt64(config.hpfb_option);
    application->userConfig.displayBuffering = RT64::UserConfiguration::DisplayBuffering::Triple;
    aero::filtering::apply(application->userConfig);
}

ultramodern::renderer::SetupResult map_setup_result(RT64::Application::SetupResult rt64_result) {
    switch (rt64_result) {
        case RT64::Application::SetupResult::Success:                  return ultramodern::renderer::SetupResult::Success;
        case RT64::Application::SetupResult::DynamicLibrariesNotFound: return ultramodern::renderer::SetupResult::DynamicLibrariesNotFound;
        case RT64::Application::SetupResult::InvalidGraphicsAPI:       return ultramodern::renderer::SetupResult::InvalidGraphicsAPI;
        case RT64::Application::SetupResult::GraphicsAPINotFound:      return ultramodern::renderer::SetupResult::GraphicsAPINotFound;
        case RT64::Application::SetupResult::GraphicsDeviceNotFound:   return ultramodern::renderer::SetupResult::GraphicsDeviceNotFound;
    }
    return ultramodern::renderer::SetupResult::GraphicsDeviceNotFound;
}

ultramodern::renderer::GraphicsApi map_graphics_api(RT64::UserConfiguration::GraphicsAPI api) {
    switch (api) {
        case RT64::UserConfiguration::GraphicsAPI::D3D12:     return ultramodern::renderer::GraphicsApi::D3D12;
        case RT64::UserConfiguration::GraphicsAPI::Vulkan:    return ultramodern::renderer::GraphicsApi::Vulkan;
        case RT64::UserConfiguration::GraphicsAPI::Metal:     return ultramodern::renderer::GraphicsApi::Metal;
        case RT64::UserConfiguration::GraphicsAPI::Automatic: return ultramodern::renderer::GraphicsApi::Auto;
    }
    return ultramodern::renderer::GraphicsApi::Auto;
}

void log_graphics_settings(const ultramodern::renderer::GraphicsConfig& config) {
    AERO_LOG_INFO("rt64", "graphics settings: %s\n", aero::config::graphics_summary(config).c_str());
}

bool shader_cache_enabled() {
    const char* text = std::getenv("AERO_SHADER_CACHE");
    return text == nullptr || (std::strcmp(text, "0") != 0 && std::strcmp(text, "off") != 0);
}

void log_shader_cache(const RT64::ShaderCacheReport& report) {
    using Result = RT64::ShaderCacheFile::Result;
    if (report.path.empty()) {
        AERO_LOG_INFO("rt64", "shader cache: off\n");
        return;
    }
    const std::string file = report.path.filename().string();
    if (report.result == Result::Loaded) {
        AERO_LOG_INFO("rt64", "shader cache: warm, %u shaders, %zu KiB of driver data from %s\n",
                      report.shaderCount, report.pipelineBytes / 1024, file.c_str());
    } else if (report.result == Result::Missing) {
        AERO_LOG_INFO("rt64", "shader cache: cold, %s will be created on exit\n", file.c_str());
    } else {
        AERO_LOG_WARN("rt64", "shader cache: %s is %s and will be rebuilt\n", file.c_str(),
                      RT64::ShaderCacheFile::resultText(report.result));
    }
}

double recent_average(const RT64::ProfilingTimer& timer) {
    return aero::render_health::recent_average(timer.data(), timer.size(), timer.index());
}

class RT64Context final : public ultramodern::renderer::RendererContext {
public:
    RT64Context(uint8_t* rdram, ultramodern::renderer::WindowHandle window_handle, bool debug) {
        static unsigned char dummy_rom_header[0x40];

        RT64::Application::Core appCore{};
#if defined(_WIN32)
        appCore.window = window_handle.window;
#elif defined(__linux__) || defined(__ANDROID__) || defined(__PROSPERO__)
        appCore.window = window_handle;
#elif defined(__APPLE__)
        appCore.window.window = window_handle.window;
        appCore.window.view = window_handle.view;
#endif

        appCore.checkInterrupts = dummy_check_interrupts;

        appCore.HEADER = dummy_rom_header;
        appCore.RDRAM = rdram;
        appCore.DMEM = DMEM;
        appCore.IMEM = IMEM;

        appCore.MI_INTR_REG = &MI_INTR_REG;

        appCore.DPC_START_REG = &DPC_START_REG;
        appCore.DPC_END_REG = &DPC_END_REG;
        appCore.DPC_CURRENT_REG = &DPC_CURRENT_REG;
        appCore.DPC_STATUS_REG = &DPC_STATUS_REG;
        appCore.DPC_CLOCK_REG = &DPC_CLOCK_REG;
        appCore.DPC_BUFBUSY_REG = &DPC_BUFBUSY_REG;
        appCore.DPC_PIPEBUSY_REG = &DPC_PIPEBUSY_REG;
        appCore.DPC_TMEM_REG = &DPC_TMEM_REG;

        ultramodern::renderer::ViRegs* vi_regs = ultramodern::renderer::get_vi_regs();
        appCore.VI_STATUS_REG = &vi_regs->VI_STATUS_REG;
        appCore.VI_ORIGIN_REG = &vi_regs->VI_ORIGIN_REG;
        appCore.VI_WIDTH_REG = &vi_regs->VI_WIDTH_REG;
        appCore.VI_INTR_REG = &vi_regs->VI_INTR_REG;
        appCore.VI_V_CURRENT_LINE_REG = &vi_regs->VI_V_CURRENT_LINE_REG;
        appCore.VI_TIMING_REG = &vi_regs->VI_TIMING_REG;
        appCore.VI_V_SYNC_REG = &vi_regs->VI_V_SYNC_REG;
        appCore.VI_H_SYNC_REG = &vi_regs->VI_H_SYNC_REG;
        appCore.VI_LEAP_REG = &vi_regs->VI_LEAP_REG;
        appCore.VI_H_START_REG = &vi_regs->VI_H_START_REG;
        appCore.VI_V_START_REG = &vi_regs->VI_V_START_REG;
        appCore.VI_V_BURST_REG = &vi_regs->VI_V_BURST_REG;
        appCore.VI_X_SCALE_REG = &vi_regs->VI_X_SCALE_REG;
        appCore.VI_Y_SCALE_REG = &vi_regs->VI_Y_SCALE_REG;

        RT64::ApplicationConfiguration appConfig;
        const auto storage = aero::paths::renderer_storage();
        appConfig.appId = storage.app_id;
        appConfig.detectDataPath = storage.detect_data_path;
        appConfig.dataPath = storage.data_path;
        appConfig.useConfigurationFile = false;
        if (shader_cache_enabled()) {
            appConfig.shaderCachePath = aero::paths::shader_cache_dir();
            appConfig.shaderCacheBuild = aero::version::text();
        }
        if (const char* text = std::getenv("AERO_RT64_WORKERS")) {
            if (const std::optional<AeroRenderWorkers> workers = aero_parse_render_workers(text)) {
                appConfig.rasterShaderThreads = workers->raster_shader;
                appConfig.ubershaderThreads = workers->ubershader;
                appConfig.textureStreamThreads = workers->texture_stream;
            } else {
                AERO_LOG_WARN("rt64", "ignoring AERO_RT64_WORKERS=\"%s\"; expected"
                              " raster,ubershader,texture counts from 0 to 64\n", text);
            }
        }

        app = std::make_unique<RT64::Application>(appCore, appConfig);

        auto cur_config = ultramodern::renderer::get_graphics_config();
        log_graphics_settings(cur_config);
        set_application_user_config(app.get(), cur_config);
        app->userConfig.developerMode = debug;
        app->enhancementConfig.f3dex.forceBranch = true;
        app->enhancementConfig.textureLOD.scale = true;

        switch (cur_config.api_option) {
            case ultramodern::renderer::GraphicsApi::D3D12:  app->userConfig.graphicsAPI = RT64::UserConfiguration::GraphicsAPI::D3D12; break;
            case ultramodern::renderer::GraphicsApi::Vulkan: app->userConfig.graphicsAPI = RT64::UserConfiguration::GraphicsAPI::Vulkan; break;
            case ultramodern::renderer::GraphicsApi::Metal:  app->userConfig.graphicsAPI = RT64::UserConfiguration::GraphicsAPI::Metal; break;
            default:                                         app->userConfig.graphicsAPI = RT64::UserConfiguration::GraphicsAPI::Automatic; break;
        }

        uint32_t thread_id = 0;
#ifdef _WIN32
        thread_id = window_handle.thread_id;
#endif
        setup_result = map_setup_result(app->setup(thread_id));
        chosen_api = map_graphics_api(app->chosenGraphicsAPI);
        if (setup_result != ultramodern::renderer::SetupResult::Success) {
            AERO_LOG_ERROR("rt64", "RT64::Application::setup FAILED (SetupResult=%d)\n",
                         (int)setup_result);
#if defined(__ANDROID__)
            aero::android::startup_error("This GPU driver cannot start AeroGauge. On Adreno devices, import a compatible Mesa Turnip ZIP in Graphics & storage. You can also select the system driver or export diagnostics below.");
#endif
            app = nullptr;
            return;
        }

        AERO_LOG_INFO("rt64", "RT64 renderer initialised (api=%d)\n", (int)chosen_api);
        const auto device = app->device->getDescription();
        const bool windows_version = chosen_api == ultramodern::renderer::GraphicsApi::D3D12;
        AERO_LOG_INFO("rt64", "GPU: %s vendor=0x%X driver=%s\n", device.name.c_str(), uint32_t(device.vendor),
                      aero::render_health::format_driver(uint32_t(device.vendor), device.driverVersion,
                                                         windows_version).c_str());
        AERO_LOG_INFO("rt64", "RT64 workers: logical=%u raster=%u ubershader=%u texture=%zu\n",
                      app->threadsAvailable, app->rasterShaderCache->threadCount,
                      app->rasterShaderCache->ubershaderThreadCount,
                      app->textureCache->streamThreads.size());

        log_shader_cache(app->shaderCacheReport);

        g_aero_active_app = app.get();
        aero::rt64_performance::attach(app.get());
        aero_scene_effects_set_supported(1);

        const std::string dump_dir = aero::config::texture_dump_dir();
        if (!dump_dir.empty()) {
            if (auto path = path_from_utf8(dump_dir, "texture_dump")) {
                app->state->dumpingTexturesDirectory = *path;
                AERO_LOG_INFO("rt64", "texture dump enabled -> %s\n", dump_dir.c_str());
            }
        }

        const std::string pack = aero::config::texture_pack_path();
        if (!pack.empty()) {
            const auto path = path_from_utf8(pack, "texture_pack");
            const bool ok = path && app->textureCache->loadReplacementDirectory(
                RT64::ReplacementDirectory(*path));
            if (ok) {
                AERO_LOG_INFO("rt64", "legacy texture_pack override active: %s; "
                              "clear texture_pack and AERO_TEXTURE_PACK to use Mods alone\n", pack.c_str());
            }
            else {
                AERO_LOG_ERROR("rt64", "legacy texture_pack override FAILED to load: %s\n", pack.c_str());
            }
        }
    }

    ~RT64Context() override {
        if (g_aero_active_app == app.get()) {
            g_aero_active_app = nullptr;
            aero::rt64_performance::detach();
            aero_scene_effects_set_supported(0);
        }
    }

    bool valid() override { return static_cast<bool>(app); }

    bool update_config(const ultramodern::renderer::GraphicsConfig& old_config,
                       const ultramodern::renderer::GraphicsConfig& new_config) override {
        if (old_config == new_config) {
            return false;
        }
        log_graphics_settings(new_config);
        set_application_user_config(app.get(), new_config);
        app->updateUserConfig(true);
        if (new_config.msaa_option != old_config.msaa_option) {
            app->updateMultisampling();
        }
        return true;
    }

    void enable_instant_present() override {
        app->enhancementConfig.presentation.mode = RT64::EnhancementConfiguration::Presentation::Mode::PresentEarly;
        app->updateEnhancementConfig();
    }

    void send_dummy_workload(uint32_t fb_address) override {
        app->state->listProcessBegin();
        app->state->rdp->setColorImage(G_IM_FMT_RGBA, G_IM_SIZ_16b, 320, fb_address);
        app->state->rdp->setOtherMode(0x382C30, 0);
        app->state->rdp->fillRect(0, 0, 320 << 2, 240 << 2);
        app->state->fullSync();
        app->state->listProcessEnd();
    }

    FILE* frame_log() {
        static FILE* f = aero::config::open_frame_log("");
        return f;
    }
    double log_now_ms() {
        static const auto t0 = std::chrono::steady_clock::now();
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    }

    static void trace_shadow_depth(const AeroShadowDepthResult& result) {
        static const bool enabled = std::getenv("AERO_SHADOW_TRACE") != nullptr;
        static AeroShadowDepthResult previous;
        if (!enabled || result == previous) return;
        previous = result;
        AERO_LOG_INFO("shadow", "course modes=%u car modes=%u patched=%u unpatched=%u\n",
                      result.course_modes, result.car_modes, result.patched_passes,
                      result.unpatched_passes);
    }

    void send_dl(const OSTask* task) override {
        const aero::render_health::StepScope health_step(aero::render_health::Step::DisplayList);
        const auto fp_start = std::chrono::steady_clock::now();
        static int count = 0;
        if (++count == 1) {
            AERO_LOG_DEBUG("rt64", "first send_dl: ucode=0x%08x ucode_data=0x%08x dl=0x%08x\n",
                         (uint32_t)task->t.ucode, (uint32_t)task->t.ucode_data,
                         (uint32_t)task->t.data_ptr);
        }
        app->state->rsp->reset();
        app->enhancementConfig.f3dex.mirroredViewCulling = aero_mirror_latched() != 0;
        trace_shadow_depth(aero_patch_racer_shadow_depth(app->core.RDRAM, 0x00800000u, task));
        if (task && app->core.RDRAM) {
            static const char* s_skip_env = std::getenv("AERO_DL_SKIP_DL");
            if (s_skip_env) {
                static uint32_t s_skip[16] = {};
                static int s_skip_n = 0;
                static bool s_skip_init = false;
                if (!s_skip_init) {
                    const char* p = s_skip_env;
                    while (*p && s_skip_n < 16) {
                        while (*p == ',' || *p == ' ') ++p;
                        if (!*p) break;
                        char* end = nullptr;
                        unsigned long v = std::strtoul(p, &end, 16);
                        if (end == p) break;
                        s_skip[s_skip_n++] = (uint32_t)v;
                        p = end;
                    }
                    s_skip_init = true;
                    std::ostringstream line;
                    line << s_skip_n << " DL(s) marked for skip: ";
                    for (int i = 0; i < s_skip_n; ++i) {
                        line << "0x" << std::hex << std::setw(8) << std::setfill('0')
                             << s_skip[i];
                        if (i + 1 != s_skip_n) line << ",";
                    }
                    line << "\n";
                    AERO_LOG_DEBUG("dl-skip", "%s", line.str().c_str());
                }
                uint8_t* rdram = app->core.RDRAM;
                uint32_t phys = (uint32_t)task->t.data_ptr & 0x3FFFFFFu;
                uint32_t seg[16] = {};
                seg[0] = 0;
                int hits = 0;
                for (uint32_t cmd = 0; cmd < 200000; ++cmd) {
                    if (phys + 8 > 0x00800000u) break;
                    uint32_t w0 = *(const uint32_t*)(rdram + phys);
                    uint32_t w1 = *(const uint32_t*)(rdram + phys + 4);
                    uint8_t  op = (w0 >> 24) & 0xFFu;
                    if (op == 0xB8u) break;
                    if (op == 0x06u) {
                        for (int i = 0; i < s_skip_n; ++i) {
                            if (w1 == s_skip[i]) {
                                *(uint32_t*)(rdram + phys) = 0u;
                                ++hits;
                                AERO_LOG_DEBUG("dl-skip", "hit 0x%08X send_dl #%d\n",
                                             s_skip[i], count);
                                break;
                            }
                        }
                    } else if (op == 0xBCu && (w0 & 0xFFu) == 0x06u) {
                        uint32_t segnum = ((w0 >> 8) & 0xFFFFu) >> 2;
                        if (segnum < 16) seg[segnum] = w1;
                    }
                    phys += 8;
                }
                if (hits) std::fflush(stderr);
            }
        }
        app->interpreter->loadUCodeGBI(task->t.ucode & 0x3FFFFFF, task->t.ucode_data & 0x3FFFFFF, true);
        app->processDisplayLists(app->core.RDRAM, task->t.data_ptr & 0x3FFFFFF, 0, true);
        aero::render_health::monitor().set_timings({recent_average(app->state->dlCpuProfiler),
                                                    recent_average(app->workloadQueue->rendererCPUProfiler),
                                                    recent_average(app->workloadQueue->rendererGPUProfiler)});
        if (aero::config::harness_log() && count % 30 == 0) {
            const ultramodern::renderer::ViRegs* vr = ultramodern::renderer::get_vi_regs();
            RT64::SharedQueueResources* sq = app->sharedQueueResources.get();
            uint32_t vi_rate, target_rate, swap_hz, interp_count, interp_presented;
            float res_scale_x, res_scale_y;
            {
                std::lock_guard<std::mutex> lock(sq->interpolatedMutex);
                const RT64::InterpolatedFrameCounters& fc =
                    sq->interpolatedFrames[sq->interpolatedFramesIndex];
                vi_rate = sq->viOriginalRate;
                target_rate = sq->targetRate;
                swap_hz = sq->swapChainRate;
                interp_count = fc.count;
                interp_presented = fc.presented;
                res_scale_x = sq->resolutionScale.x;
                res_scale_y = sq->resolutionScale.y;
            }
            AERO_LOG_DEBUG("rt64", "send_dl count=%d VI_ORIGIN=0x%08x VI_STATUS=0x%04x VI_WIDTH=%u"
                         " | viRate=%u targetRate=%u swapHz=%u interp count=%u presented=%u"
                         " | resScale=%.3fx%.3f\n",
                         count, vr->VI_ORIGIN_REG, vr->VI_STATUS_REG, vr->VI_WIDTH_REG,
                         vi_rate, target_rate, swap_hz, interp_count, interp_presented,
                         res_scale_x, res_scale_y);
            RT64::RasterShaderCache* shaders = app->rasterShaderCache.get();
            RT64::TextureCache* textures = app->textureCache.get();
            size_t shaders_queued, shaders_ready, textures_queued;
            int shaders_busy, textures_busy;
            {
                std::lock_guard<std::mutex> lock(shaders->descQueueMutex);
                shaders_queued = shaders->descQueue.size();
                shaders_busy = shaders->descQueueActiveCount;
            }
            {
                std::lock_guard<std::mutex> lock(shaders->GPUShadersMutex);
                shaders_ready = shaders->GPUShaders.size();
            }
            {
                std::lock_guard<std::mutex> lock(textures->streamDescStackMutex);
                textures_queued = textures->streamDescStack.size();
                textures_busy = textures->streamDescStackActiveCount;
            }
            AERO_LOG_DEBUG("rt64", "workers count=%d shaders queued=%zu busy=%d ready=%zu"
                           " | textures queued=%zu busy=%d\n",
                           count, shaders_queued, shaders_busy, shaders_ready,
                           textures_queued, textures_busy);
        }
        const double dur = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - fp_start).count();
        aero::race_pacing::monitor().add_display_list({
            .total_ms = dur, .gpu_ms = app->state->syncWaits.gpu, .textures_ms = app->state->syncWaits.textures,
            .queue_ms = app->state->syncWaits.queue});
        if (FILE* f = frame_log()) {
            if (dur > 10.0) {
                std::fprintf(f, "[gfx-pace] t=%.1f send_dl dur=%.2fms count=%d hb=%d\n",
                             log_now_ms(), dur, count, (count % 30 == 0) ? 1 : 0);
                std::fflush(f);
            }
        }
    }

    void apply_changed_filtering() {
        const uint32_t revision = aero::options::revision();
        if (revision == filtering_revision) return;
        filtering_revision = revision;
        if (aero::filtering::apply(app->userConfig)) app->updateUserConfig(false);
    }

    uint32_t filtering_revision = aero::options::revision();

    void log_race_pacing(const std::optional<aero::race_pacing::Report>& report) const {
        if (!report) return;
        AERO_LOG_INFO("pace", "%s\n", aero::race_pacing::format(*report, get_display_framerate()).c_str());
        for (const auto& list : report->slowest) {
            if (list.total_ms <= aero::race_pacing::kRefreshMs) break;
            AERO_LOG_INFO("pace", "%s\n", aero::race_pacing::format(list).c_str());
        }
    }

    void track_race_pacing() const {
        using aero::race_pacing::Stage;
        const auto word = [this](uint32_t address) {
            return *reinterpret_cast<const uint32_t*>(app->core.RDRAM + (address - uint32_t(RDRAM_SEGMENT)));
        };
        const uint32_t phase = word(SCENE_PHASE);
        const bool in_race = word(SCENE_CURRENT) == SCENE_RACE;
        const Stage stage = in_race && phase == PHASE_RACING ? Stage::Racing
            : in_race && phase == PHASE_PAUSED ? Stage::Paused : Stage::Ended;
        const uint32_t framebuffer = ultramodern::renderer::get_vi_regs()->VI_ORIGIN_REG;
        log_race_pacing(aero::race_pacing::monitor().refresh(stage, framebuffer));
        using Scene = aero::rt64_performance::Scene;
        const Scene scene = stage == Stage::Racing ? Scene::Racing : stage == Stage::Paused ? Scene::Paused : Scene::Other;
        aero::rt64_performance::refresh(app.get(), scene, framebuffer);
    }

    void update_screen() override {
        track_race_pacing();
        const aero::render_health::StepScope health_step(aero::render_health::Step::ScreenUpdate);
        apply_changed_filtering();
        if (auto paths = aero::mods::take_texture_pack_update()) {
            std::vector<RT64::ReplacementDirectory> directories;
            directories.reserve(paths->size() + 1);
            for (const auto& path : *paths) directories.emplace_back(path);

            const std::string legacy_pack = aero::config::texture_pack_path();
            if (!legacy_pack.empty()) {
                if (auto path = path_from_utf8(legacy_pack, "texture_pack"))
                    directories.emplace_back(*path);
            }

            if (directories.empty()) app->textureCache->clearReplacementDirectories();
            else app->textureCache->loadReplacementDirectories(directories);
        }
        FILE* f = frame_log();
        if (f == nullptr) {
            app->updateScreen();
            return;
        }
        static std::chrono::steady_clock::time_point last{};
        const auto start = std::chrono::steady_clock::now();
        if (last.time_since_epoch().count() != 0) {
            double gap = std::chrono::duration<double, std::milli>(start - last).count();
            if (gap > 25.0) {
                std::fprintf(f, "[gfx-pace] t=%.1f GAP between update_screen calls: %.2fms\n", log_now_ms(), gap);
                std::fflush(f);
            }
        }
        last = start;
        app->updateScreen();
        double dur = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (dur > 10.0) {
            std::fprintf(f, "[gfx-pace] t=%.1f update_screen dur=%.2fms\n", log_now_ms(), dur);
            std::fflush(f);
        }
    }

    void shutdown() override {
        log_race_pacing(aero::race_pacing::monitor().finish());
        if (app != nullptr) {
            app->end();
        }
    }

    uint32_t get_display_framerate() const override {
        return app->presentQueue->ext.sharedResources->swapChainRate;
    }

    float get_resolution_scale() const override {
        constexpr int ReferenceHeight = 240;
        switch (app->userConfig.resolution) {
            case RT64::UserConfiguration::Resolution::WindowIntegerScale:
                if (app->sharedQueueResources->swapChainHeight > 0) {
                    return std::max(float((app->sharedQueueResources->swapChainHeight + ReferenceHeight - 1) / ReferenceHeight), 1.0f);
                }
                return 1.0f;
            case RT64::UserConfiguration::Resolution::Manual:
                return float(app->userConfig.resolutionMultiplier);
            case RT64::UserConfiguration::Resolution::Original:
            default:
                return 1.0f;
        }
    }

private:
    std::unique_ptr<RT64::Application> app;
};

}

extern "C" uint32_t aero_ws_get_output_aspect_bits(void) {
    float aspect = 4.0f / 3.0f;
    const auto cfg = ultramodern::renderer::get_graphics_config();
    auto* active_app = g_aero_active_app.load(std::memory_order_acquire);
    if (cfg.ar_option == ultramodern::renderer::AspectRatio::Expand &&
        active_app && active_app->sharedQueueResources) {
        auto& shared = *active_app->sharedQueueResources;
        std::scoped_lock<std::mutex> lock(shared.configurationMutex);
        if (shared.swapChainWidth > 0 && shared.swapChainHeight > 0)
            aspect = std::max(aspect, float(shared.swapChainWidth) / float(shared.swapChainHeight));
    }
    uint32_t bits;
    std::memcpy(&bits, &aspect, sizeof(bits));
    return bits;
}

extern "C" uint32_t aero_ws_get_hud_rect_aspect_bits(void) {
    const float source = 4.0f / 3.0f;
    float aspect = source;
    const auto cfg = ultramodern::renderer::get_graphics_config();
    RT64::Application* active_app = g_aero_active_app.load(std::memory_order_acquire);
    if (cfg.ar_option == ultramodern::renderer::AspectRatio::Expand &&
        active_app != nullptr && active_app->sharedQueueResources) {
        auto& shared = *active_app->sharedQueueResources;
        std::scoped_lock<std::mutex> configuration_lock(shared.configurationMutex);
        uint32_t w = shared.swapChainWidth;
        uint32_t h = shared.swapChainHeight;
        if (w > 0 && h > 0) {
            float display = float(w) / float(h);
            if (display > source) {
                float ext_percentage;
                switch (cfg.hr_option) {
                    case ultramodern::renderer::HUDRatioMode::Full:
                        ext_percentage = 1.0f;
                        break;
                    case ultramodern::renderer::HUDRatioMode::Clamp16x9:
                        ext_percentage = aero_ws_hud_clamp_ext_percentage(
                            display, source, 16.0f / 9.0f);
                        break;
                    case ultramodern::renderer::HUDRatioMode::Original:
                    default:
                        ext_percentage = 0.0f;
                        break;
                }
                aspect = aero_ws_hud_effective_rect_aspect(display, source, ext_percentage);
            }
        }
    }
    uint32_t bits;
    std::memcpy(&bits, &aspect, sizeof(bits));
    return bits;
}

namespace aero_rt64 {

bool enabled() {
    const char* v = std::getenv("AERO_HEADLESS");
    return !(v != nullptr && v[0] == '1');
}

std::unique_ptr<ultramodern::renderer::RendererContext>
create_render_context(uint8_t* rdram, ultramodern::renderer::WindowHandle window_handle,
                      bool developer_mode) {
    auto ctx = std::make_unique<RT64Context>(rdram, window_handle, developer_mode);
    if (!ctx->valid()) {
#if defined(__ANDROID__)
        aero::android::startup_error("This GPU driver cannot start AeroGauge. On Adreno devices, try importing a compatible Mesa Turnip ZIP in Graphics & storage. You can also select the system driver or export diagnostics below.");
#endif
        return nullptr;
    }
    return ctx;
}

}

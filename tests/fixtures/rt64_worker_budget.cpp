#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>

namespace RT64 {
@PRODUCTION_TYPES@

@PRODUCTION_RESOLVER@
}

static int failures = 0;

static void expect(uint32_t threads, RT64::ApplicationConfiguration config,
                   uint32_t raster, uint32_t uber, uint32_t texture) {
    const RT64::ApplicationWorkerCounts counts = RT64::resolveApplicationWorkerCounts(threads, config);
    if (counts.rasterShaderThreads != raster || counts.ubershaderThreads != uber ||
        counts.textureStreamThreads != texture) {
        std::fprintf(stderr, "threads=%u configured=%u/%u/%u: got %u/%u/%u, expected %u/%u/%u\n",
                     threads, config.rasterShaderThreads, config.ubershaderThreads,
                     config.textureStreamThreads, counts.rasterShaderThreads,
                     counts.ubershaderThreads, counts.textureStreamThreads, raster, uber, texture);
        ++failures;
    }
}

struct Capabilities { int shaderFormat = 0; bool raytracing = false; };
struct Interface { Capabilities getCapabilities() { return {}; } };
struct ShaderLibrary {};
struct RasterShaderCache {
    uint32_t threads, ubershaderThreads;
    RasterShaderCache(uint32_t threads, uint32_t ubershaderThreads) : threads(threads), ubershaderThreads(ubershaderThreads) {}
    void setup(Interface *, int, ShaderLibrary *, int) {}
    void prewarm(int) {}
};
struct TextureCache {
    uint32_t threads;
    TextureCache(int *, int *, uint32_t threads, ShaderLibrary *) : threads(threads) {}
};

static void expectSetup(uint32_t threadsAvailable, RT64::ApplicationConfiguration appConfig,
                        uint32_t raster, uint32_t uber, uint32_t texture) {
    using namespace RT64;
    auto device = std::make_unique<Interface>(), renderInterface = std::make_unique<Interface>();
    auto shaderLibrary = std::make_unique<ShaderLibrary>();
    auto textureDirectWorker = std::make_unique<int>(), textureCopyWorker = std::make_unique<int>();
    std::unique_ptr<RasterShaderCache> rasterShaderCache;
    std::unique_ptr<TextureCache> textureCache;
    const int multisampling = 0, cachedShaders = 0;
    @PRODUCTION_SETUP@
    if (rasterShaderCache->threads != raster || rasterShaderCache->ubershaderThreads != uber ||
        textureCache->threads != texture) {
        std::fprintf(stderr, "threads=%u: setup created %u/%u/%u workers, expected %u/%u/%u\n",
                     threadsAvailable, rasterShaderCache->threads, rasterShaderCache->ubershaderThreads,
                     textureCache->threads, raster, uber, texture);
        ++failures;
    }
}

int main() {
    const RT64::ApplicationConfiguration automatic;
    expect(1, automatic, 1, 1, 1);
    expect(2, automatic, 1, 1, 1);
    expect(4, automatic, 2, 2, 1);
    expect(8, automatic, 4, 6, 2);
    expect(24, automatic, 12, 22, 6);

    RT64::ApplicationConfiguration configured;
    configured.rasterShaderThreads = 3;
    configured.ubershaderThreads = 2;
    configured.textureStreamThreads = 5;
    expect(2, configured, 3, 2, 5);
    expect(24, configured, 3, 2, 5);

    RT64::ApplicationConfiguration partial;
    partial.ubershaderThreads = 1;
    expect(4, partial, 2, 1, 1);
    expect(24, partial, 12, 1, 6);
    expectSetup(8, automatic, 4, 6, 2);
    expectSetup(8, configured, 3, 2, 5);
    return failures == 0 ? 0 : 1;
}

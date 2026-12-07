#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>

namespace RT64 {
// PRODUCTION_TYPES

// PRODUCTION_RESOLVER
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

int main() {
    const RT64::ApplicationConfiguration automatic;
    // Zero keeps the pinned formulas: half, all but two, and a quarter of the
    // logical threads, each at least one.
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
    return failures == 0 ? 0 : 1;
}

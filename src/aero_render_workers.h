#ifndef AERO_RENDER_WORKERS_H
#define AERO_RENDER_WORKERS_H

#include <cstdint>
#include <optional>

// Counts for RT64's three background pools: specialised shader compilation,
// start-up ubershader pipeline creation, and texture-pack streaming. Zero keeps
// RT64's automatic count for that pool (patch 0063). The port passes these to
// RT64::ApplicationConfiguration before Application::setup creates the pools.
struct AeroRenderWorkers {
    uint32_t raster_shader = 0;
    uint32_t ubershader = 0;
    uint32_t texture_stream = 0;
};

// Parse AERO_RT64_WORKERS="raster,ubershader,texture", the measurement override
// for issue #82. Each count is plain decimal from 0 to 64. Anything else is
// rejected as a whole so a typo cannot silently run a different budget.
inline std::optional<AeroRenderWorkers> aero_parse_render_workers(const char* text) {
    if (text == nullptr) return std::nullopt;
    uint32_t counts[3] = {};
    for (int index = 0; index < 3; ++index) {
        if (*text < '0' || *text > '9') return std::nullopt;
        uint32_t value = 0;
        while (*text >= '0' && *text <= '9') {
            value = value * 10 + uint32_t(*text - '0');
            if (value > 64) return std::nullopt;
            ++text;
        }
        counts[index] = value;
        if (index < 2 && *text++ != ',') return std::nullopt;
    }
    if (*text != '\0') return std::nullopt;
    return AeroRenderWorkers{counts[0], counts[1], counts[2]};
}

#endif

#ifndef AERO_RENDER_WORKERS_H
#define AERO_RENDER_WORKERS_H

#include <cstdint>
#include <optional>

struct AeroRenderWorkers {
    uint32_t raster_shader = 0;
    uint32_t ubershader = 0;
    uint32_t texture_stream = 0;
};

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

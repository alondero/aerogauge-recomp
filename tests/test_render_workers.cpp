#include "aero_render_workers.h"

#include <cstdio>
#include <cstdlib>

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

static bool parses_to(const char* text, uint32_t raster, uint32_t uber, uint32_t texture) {
    const std::optional<AeroRenderWorkers> workers = aero_parse_render_workers(text);
    return workers && workers->raster_shader == raster && workers->ubershader == uber &&
           workers->texture_stream == texture;
}

int main() {
    require(parses_to("1,2,3", 1, 2, 3), "three counts select raster, ubershader and texture workers");
    require(parses_to("0,0,0", 0, 0, 0), "zero keeps RT64's automatic count");
    require(parses_to("0,1,0", 0, 1, 0), "one pool can be pinned while the others stay automatic");
    require(parses_to("64,64,64", 64, 64, 64), "64 workers is the largest accepted count");

    require(!aero_parse_render_workers(nullptr), "an unset variable is not an override");
    require(!aero_parse_render_workers(""), "an empty variable is not an override");
    require(!aero_parse_render_workers("1,2"), "all three pools must be named");
    require(!aero_parse_render_workers("1,2,3,4"), "extra counts are rejected");
    require(!aero_parse_render_workers("1,,3"), "empty counts are rejected");
    require(!aero_parse_render_workers("a,b,c"), "counts must be decimal");
    require(!aero_parse_render_workers("-1,2,3"), "negative counts are rejected");
    require(!aero_parse_render_workers("1, 2,3"), "whitespace is rejected rather than guessed");
    require(!aero_parse_render_workers("65,1,1"), "counts above 64 are rejected");
    require(!aero_parse_render_workers("99999999999,1,1"), "overflowing counts are rejected");
    std::puts("PASS render workers: AERO_RT64_WORKERS parses exactly three bounded counts");
}

#include "aero_overlay_list.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "aero_gfx_commands.h"

namespace aero::overlay {

void load_image(Writer& out, const ImageLoad& image) {
    constexpr uint32_t kBytesPerTexel = 2, kBytesPerLine = 8;
    const uint32_t line = TILE_LINE(image.width * kBytesPerTexel / kBytesPerLine);
    const uint32_t size = (image.width - 1) << 14 | (image.height - 1) << 2;
    out.command(GFX_SET_TEXTURE_IMAGE | IMAGE_GREY_ALPHA_16 | IMAGE_WIDTH(image.width), image.address);
    out.command(GFX_SET_TILE | IMAGE_GREY_ALPHA_16 | line | TILE_MEMORY(image.memory), LOAD_TILE_INDEX);
    out.command(GFX_LOAD_SYNC, 0);
    out.command(GFX_LOAD_TILE, LOAD_TILE_INDEX | size);
    out.command(GFX_PIPE_SYNC, 0);
    out.command(GFX_SET_TILE | IMAGE_GREY_ALPHA_16 | line | TILE_MEMORY(image.memory),
                TILE_INDEX(image.tile) | TEXTURE_CLAMP_BOTH);
    out.command(GFX_SET_TILE_SIZE, TILE_INDEX(image.tile) | size);
}

static int32_t fixed_point(float value) {
    using Limits = std::numeric_limits<int32_t>;
    if (std::isnan(value)) return 0;
    return static_cast<int32_t>(std::llround(std::clamp<double>(value * 65536.0, Limits::min(), Limits::max())));
}

void store_scaled_matrix(Writer& out, float scale, Vector position) {
    constexpr int kElements = 16;
    const float elements[kElements] = {scale, 0, 0, 0, 0, scale, 0, 0, 0, 0, scale, 0,
                                       position.x, position.y, position.z, 1};
    int32_t fixed[kElements];
    for (int i = 0; i < kElements; ++i) fixed[i] = fixed_point(elements[i]);
    for (int i = 0; i < kElements; i += 2) {
        out.word((static_cast<uint32_t>(fixed[i]) & 0xFFFF0000u) | static_cast<uint32_t>(fixed[i + 1]) >> 16);
    }
    for (int i = 0; i < kElements; i += 2) {
        out.word(static_cast<uint32_t>(fixed[i]) << 16 | (static_cast<uint32_t>(fixed[i + 1]) & 0xFFFFu));
    }
}

}

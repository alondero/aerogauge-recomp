#ifndef AERO_FILTERING_H
#define AERO_FILTERING_H

#include "aero_settings.h"

namespace aero::filtering {

template <typename Configuration>
bool apply(Configuration& configuration) {
    using Upscale2D = decltype(configuration.upscale2D);
    using Filtering = decltype(configuration.filtering);
    const int texture = aero_setting_int(AERO_SETTING_TEXTURE_FILTERING);
    const bool three_point = texture == TEXTURE_FILTERING_N64_THREE_POINT;
    const bool point = texture == TEXTURE_FILTERING_NEAREST;

    const int anisotropy = aero_setting_int(AERO_SETTING_ANISOTROPIC_FILTERING);
    const int samples = anisotropy == ANISOTROPY_OFF ? 1 : 2 << anisotropy;

    Upscale2D upscale = Upscale2D::ScaledOnly;
    switch (aero_setting_int(AERO_SETTING_UPSCALE_2D)) {
        case UPSCALE_2D_ORIGINAL: upscale = Upscale2D::Original; break;
        case UPSCALE_2D_ALL: upscale = Upscale2D::All; break;
        default: break;
    }

    Filtering picture = Filtering::AntiAliasedPixelScaling;
    switch (aero_setting_int(AERO_SETTING_VI_FILTERING)) {
        case VI_FILTERING_LINEAR: picture = Filtering::Linear; break;
        case VI_FILTERING_NEAREST: picture = Filtering::Nearest; break;
        default: break;
    }

    const bool changed = configuration.threePointFiltering != three_point || configuration.pointFiltering != point ||
                         configuration.maxAnisotropy != samples || configuration.upscale2D != upscale ||
                         configuration.filtering != picture;
    configuration.threePointFiltering = three_point;
    configuration.pointFiltering = point;
    configuration.maxAnisotropy = samples;
    configuration.upscale2D = upscale;
    configuration.filtering = picture;
    return changed;
}

}

#endif

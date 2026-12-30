#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "aero_filtering.h"
#include "aero_haze_math.h"
#include "aero_settings.h"

namespace options = aero::options;

static int failures = 0;

static void expect(bool condition, const char* what) {
    if (condition) return;
    std::fprintf(stderr, "FAIL: %s\n", what);
    ++failures;
}

static void set_environment(const char* name, const char* value) {
#if defined(_WIN32)
    _putenv_s(name, value != nullptr ? value : "");
#else
    if (value != nullptr) setenv(name, value, 1);
    else unsetenv(name);
#endif
    aero_settings_reload();
}

struct Configuration {
    enum class Upscale2D { Original, ScaledOnly, All, OptionCount };
    enum class Filtering { Nearest, Linear, AntiAliasedPixelScaling, OptionCount };
    bool threePointFiltering = true;
    bool pointFiltering = false;
    int maxAnisotropy = 16;
    Upscale2D upscale2D = Upscale2D::ScaledOnly;
    Filtering filtering = Filtering::AntiAliasedPixelScaling;
    bool operator==(const Configuration&) const = default;
};

static Configuration configured(const char* name, const char* value) {
    set_environment(name, value);
    Configuration configuration;
    aero::filtering::apply(configuration);
    set_environment(name, nullptr);
    return configuration;
}

static void test_filtering() {
    using Upscale2D = Configuration::Upscale2D;
    using Filtering = Configuration::Filtering;
    aero_settings_reload();
    Configuration untouched;
    expect(!aero::filtering::apply(untouched) && untouched == Configuration{}, "the defaults keep the renderer's own settings");

    const auto modern = configured("AERO_TEXTURE_FILTERING", "ModernBilinear");
    expect(!modern.threePointFiltering && !modern.pointFiltering, "modern smoothing turns three-point filtering off");
    const auto sharp = configured("AERO_TEXTURE_FILTERING", "Nearest");
    expect(!sharp.threePointFiltering && sharp.pointFiltering, "sharp textures are not filtered");
    expect(configured("AERO_TEXTURE_FILTERING", "Smudged") == Configuration{}, "an unknown filter keeps the default");

    expect(configured("AERO_ANISOTROPIC_FILTERING", "Off").maxAnisotropy == 1, "anisotropy can be turned off");
    expect(configured("AERO_ANISOTROPIC_FILTERING", "4x").maxAnisotropy == 4, "4x anisotropy");
    expect(configured("AERO_ANISOTROPIC_FILTERING", "8x").maxAnisotropy == 8, "8x anisotropy");
    expect(configured("AERO_ANISOTROPIC_FILTERING", "16x").maxAnisotropy == 16, "16x anisotropy");

    expect(configured("AERO_UPSCALE_2D", "Original").upscale2D == Upscale2D::Original, "2D images can stay original");
    expect(configured("AERO_UPSCALE_2D", "All").upscale2D == Upscale2D::All, "every 2D image can be scaled");
    expect(configured("AERO_VI_FILTERING", "Linear").filtering == Filtering::Linear, "the picture can be smoothed");
    expect(configured("AERO_VI_FILTERING", "Nearest").filtering == Filtering::Nearest, "the picture can stay sharp");

    set_environment("AERO_TEXTURE_FILTERING", "Nearest");
    Configuration live;
    expect(aero::filtering::apply(live) && !aero::filtering::apply(live), "a change is reported once");
    set_environment("AERO_TEXTURE_FILTERING", nullptr);
}

static bool same(const AeroHaze& a, const AeroHaze& b) {
    for (int i = 0; i < 4; ++i)
        if (a.color[i] != b.color[i]) return false;
    return a.near == b.near && a.far == b.far;
}

static bool survives_display_list(const AeroHaze& haze) {
    const uint32_t range = uint32_t(haze.far - haze.near);
    const auto slope = int16_t(128000u / range);
    const auto offset = int16_t((((0u - uint32_t(haze.near)) << 8) + 128000u) / range);
    for (int depth = 0; depth <= 1000; ++depth) {
        const float drawn = float(depth - 500) / 500.0f * float(slope) + float(offset);
        const float wanted = float(depth - haze.near) / float(range) * 256.0f;
        if (std::fabs(drawn - wanted) > 2.0f) return false;
    }
    return true;
}

static void test_haze() {
    const AeroHaze retail = {{99, 90, 90, 255}, 996, 1000};
    for (int course = -1; course <= AERO_HAZE_COURSES; ++course) {
        for (const float scale : {0.0f, 1.0f, 2.0f, 4.0f, 10.0f, 100.0f}) {
            expect(same(aero_haze_for_course(HAZE_ORIGINAL, course, retail, scale), retail), "Original keeps the game's fog");
            const AeroHaze off = aero_haze_for_course(HAZE_OFF, course, retail, scale);
            expect(off.near < off.far && aero_haze_opacity(off, 400.0f, scale) == 0.0f, "Off leaves the view clear");
            const float horizon = scale == 0.0f ? 1e6f : 500.0f * scale;
            expect(aero_haze_opacity(off, horizon, scale) < 0.01f, "Off leaves the horizon clear");
            expect(survives_display_list(off), "the game encodes the cleared fog without wrapping");
            if (course < 0 || course >= AERO_HAZE_COURSES) {
                expect(same(aero_haze_for_course(HAZE_SUBTLE, course, retail, scale), retail), "an unknown course keeps its fog");
                continue;
            }
            const AeroHaze subtle = aero_haze_for_course(HAZE_SUBTLE, course, retail, scale);
            const AeroHaze cinematic = aero_haze_for_course(HAZE_CINEMATIC, course, retail, scale);
            for (const AeroHaze& haze : {subtle, cinematic}) {
                expect(haze.far - haze.near >= 4, "the fog slope fits the display list");
                expect(survives_display_list(haze), "the game encodes the fog without wrapping");
                expect(haze.near > 0 && haze.near < 1000 && haze.color[3] == 255, "haze parameters stay in range");
                expect(aero_haze_opacity(haze, 120.0f, scale) == 0.0f, "nearby track stays clear");
                float previous = 0.0f;
                for (float distance = 50.0f; distance < 50000.0f; distance *= 1.1f) {
                    const float opacity = aero_haze_opacity(haze, distance, scale);
                    expect(opacity >= previous, "haze only thickens with distance");
                    previous = opacity;
                }
                if (scale != 0.0f && scale <= 4.0f)
                    expect(aero_haze_opacity(haze, 500.0f * scale, scale) >= 0.99f, "a near horizon is hidden completely");
                else expect(previous < 1.0f, "a far horizon stays visible");
            }
            expect(aero_haze_opacity(cinematic, 450.0f, scale) > aero_haze_opacity(subtle, 450.0f, scale),
                   "Cinematic is thicker than Subtle");
        }
    }
}

int main() {
    test_filtering();
    test_haze();
    return failures != 0;
}

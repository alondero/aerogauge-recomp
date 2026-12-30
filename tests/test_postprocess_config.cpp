#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

#include "aero_post_process.h"
#include "aero_settings.h"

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

static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

static bool unit(float value) { return value >= 0.0f && value <= 1.0f; }

static const AeroPostProcessTelemetry kFlatOut = {1.0f, 1.0f, 1, 0};

static void test_off_is_a_bypass() {
    for (const char* name : {static_cast<const char*>(nullptr), "Off", "0"}) {
        set_environment("AERO_POST_PROCESS", name);
        const AeroPostProcess effects = aero_post_process_for(kFlatOut);
        expect(effects.bloom == 0.0f && effects.speed_blur == 0.0f && effects.vignette == 0.0f && effects.grade == 0.0f,
               "Off sets every strength to exactly zero");
        expect(aero_post_process_is_off(effects) != 0, "Off bypasses the effects");
        expect(aero_post_process_pack(effects) == 0, "Off packs to nothing");
    }
}

static void test_looks_grow_stronger() {
    float bloom = 0.0f;
    float blur = 0.0f;
    for (const char* name : {"Subtle", "Modern", "Neon"}) {
        set_environment("AERO_POST_PROCESS", name);
        const AeroPostProcess effects = aero_post_process_for(kFlatOut);
        expect(effects.bloom > bloom && effects.speed_blur > blur, "each look is stronger than the one before");
        expect(unit(effects.bloom) && unit(effects.speed_blur) && unit(effects.vignette) && unit(effects.grade),
               "strengths stay between zero and one");
        expect(!aero_post_process_is_off(effects), "a look is not a bypass");
        bloom = effects.bloom;
        blur = effects.speed_blur;
    }
}

static void test_blur_follows_the_race() {
    set_environment("AERO_POST_PROCESS", "Modern");
    const float boosted = aero_post_process_for(kFlatOut).speed_blur;
    expect(aero_post_process_for({1.0f, 0.0f, 1, 0}).speed_blur < boosted, "Turbo adds blur");
    expect(aero_post_process_for({0.2f, 0.0f, 1, 0}).speed_blur == 0.0f, "slow driving is not blurred");
    expect(aero_post_process_for({1.0f, 1.0f, 1, 1}).speed_blur < boosted, "split screen is blurred less");
    const AeroPostProcess paused = aero_post_process_for({1.0f, 1.0f, 0, 0});
    expect(paused.speed_blur == 0.0f, "menus and pause are not blurred");
    expect(paused.bloom == aero_post_process_for(kFlatOut).bloom, "pausing keeps the rest of the look");
}

static void test_telemetry_is_normalized() {
    expect(aero_post_process_speed(0.0f) == 0.0f && aero_post_process_speed(-50.0f) == 0.0f, "speed starts at zero");
    expect(near(aero_post_process_speed(125.0f), 0.5f), "half of full speed is one half");
    expect(aero_post_process_speed(9999.0f) == 1.0f, "speed stops at one");
    expect(aero_post_process_speed(std::numeric_limits<float>::quiet_NaN()) == 0.0f, "an invalid speed is zero");
    float boost = 0.0f;
    int frames = 0;
    for (; boost < 1.0f && frames < 60; ++frames) boost = aero_post_process_boost(boost, 1);
    expect(frames > 2 && frames < 20, "boost ramps in over a few frames");
    expect(aero_post_process_boost(boost, 0) < 1.0f, "boost ramps out");
    expect(aero_post_process_boost(0.0f, 0) == 0.0f, "boost stops at zero");
}

static void test_custom_strengths_are_clamped() {
    set_environment("AERO_POST_PROCESS", "Custom");
    set_environment("AERO_BLOOM_INTENSITY", "50");
    set_environment("AERO_SPEED_BLUR", "0");
    set_environment("AERO_VIGNETTE", "0");
    set_environment("AERO_TONEMAP", "Off");
    AeroPostProcess effects = aero_post_process_for(kFlatOut);
    expect(near(effects.bloom, 0.5f), "Custom uses the bloom slider");
    expect(effects.speed_blur == 0.0f && effects.vignette == 0.0f && effects.grade == 0.0f,
           "each effect can be turned off alone");
    set_environment("AERO_BLOOM_INTENSITY", "0");
    expect(aero_post_process_is_off(aero_post_process_for(kFlatOut)) != 0, "Custom with nothing on is a bypass");
    set_environment("AERO_BLOOM_INTENSITY", "900");
    set_environment("AERO_SPEED_BLUR", "-20");
    set_environment("AERO_TONEMAP", "ACES");
    effects = aero_post_process_for(kFlatOut);
    expect(unit(effects.bloom) && unit(effects.speed_blur), "out of range sliders are clamped");
    expect(effects.grade == 1.0f, "ACES turns the grade on");
}

static void test_packing() {
    expect(aero_post_process_pack({1.0f, 0.0f, 0.0f, 0.0f}) == 0x000000FFu, "bloom is the first byte");
    expect(aero_post_process_pack({0.0f, 1.0f, 0.0f, 0.0f}) == 0x0000FF00u, "blur is the second byte");
    expect(aero_post_process_pack({0.0f, 0.0f, 1.0f, 0.0f}) == 0x00FF0000u, "vignette is the third byte");
    expect(aero_post_process_pack({0.0f, 0.0f, 0.0f, 1.0f}) == 0xFF000000u, "grade is the fourth byte");
    expect(aero_post_process_pack({7.0f, -3.0f, 0.0f, 0.0f}) == 0x000000FFu, "packing clamps");
}

int main() {
    test_off_is_a_bypass();
    test_looks_grow_stronger();
    test_blur_follows_the_race();
    test_telemetry_is_normalized();
    test_custom_strengths_are_clamped();
    test_packing();
    if (failures != 0) return EXIT_FAILURE;
    std::puts("postprocess_config: PASS");
    return EXIT_SUCCESS;
}

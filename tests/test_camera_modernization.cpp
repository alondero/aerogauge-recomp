#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

#include "aero_camera_math.h"

static int failures = 0;

static void expect(bool condition, const char* what) {
    if (condition) return;
    std::fprintf(stderr, "FAIL: %s\n", what);
    ++failures;
}

static float dot(AeroCameraPoint a, AeroCameraPoint b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

static AeroCameraDrive drive_at(float speed, bool boosting = false, float impact = 0.0f) {
    return {.speed = speed, .boosting = boosting, .impact = impact, .roll = 0.0f,
            .widening_strength = 1.0f, .shake_strength = 1.0f};
}

static AeroCameraMotion settled(const AeroCameraDrive& drive) {
    AeroCameraMotion motion{};
    for (int i = 0; i < 300; ++i) aero_camera_advance(&motion, &drive);
    return motion;
}

static void test_speed() {
    float previous = -1.0f;
    for (int speed = 0; speed <= 250; ++speed) {
        const float widening = settled(drive_at(float(speed))).speed_widening;
        expect(widening >= previous, "the view never narrows as speed rises");
        previous = widening;
    }
    expect(std::fabs(previous - AERO_CAMERA_SPEED_WIDENING) < 0.05f, "top speed widens by the full amount");
    for (float speed : {-1.0f, -INFINITY, std::numeric_limits<float>::quiet_NaN()}) {
        expect(aero_camera_speed_widening(speed) == 0.0f, "an invalid speed does not move the camera");
    }
    expect(aero_camera_speed_widening(1e9f) <= AERO_CAMERA_SPEED_WIDENING, "speed widening is bounded");
}

static void test_boost() {
    AeroCameraMotion motion{};
    const auto boost = drive_at(0.0f, true), rest = drive_at(0.0f);
    float previous = 0.0f;
    for (int i = 0; i < 30; ++i) {
        aero_camera_advance(&motion, &boost);
        expect(motion.boost_widening >= previous, "the boost punch rises while boosting");
        previous = motion.boost_widening;
    }
    expect(previous > AERO_CAMERA_BOOST_WIDENING * 0.9f && previous <= AERO_CAMERA_BOOST_WIDENING,
           "a held boost reaches the full punch");
    for (int i = 0; i < 300; ++i) {
        aero_camera_advance(&motion, &rest);
        expect(motion.boost_widening <= previous, "the boost punch falls after the boost");
        previous = motion.boost_widening;
    }
    expect(motion.boost_widening == 0.0f, "the boost punch returns to exactly zero");
}

static void test_limits() {
    for (float base : {0.0f, 50.0f, 80.0f, 110.0f, 500.0f}) {
        for (float widening : {0.0f, 8.0f, 23.0f, 1000.0f}) {
            const float fov = aero_camera_field_of_view(base, widening);
            expect(fov >= AERO_CAMERA_LOWEST_FOV && fov <= AERO_CAMERA_HIGHEST_FOV, "the field of view is clamped");
        }
    }
    expect(aero_camera_base_field_of_view(59.0f, AERO_CAMERA_RETAIL_FOV) == 59.0f &&
           aero_camera_base_field_of_view(50.0f, AERO_CAMERA_RETAIL_FOV) == 50.0f,
           "the default keeps both regions' split-screen views");
}

static void test_shake() {
    AeroCameraMotion motion{};
    const auto hit = drive_at(100.0f, false, 1.0f), clear = drive_at(100.0f);
    aero_camera_advance(&motion, &hit);
    float strongest = 0.0f;
    for (unsigned frame = 0; frame < 8; ++frame) {
        const auto offset = aero_camera_shake_offset(&motion, frame);
        strongest = std::max(strongest, std::fabs(offset.x) + std::fabs(offset.y));
    }
    expect(strongest > 0.0f, "an impact shakes the camera");
    for (int i = 0; i < 300; ++i) aero_camera_advance(&motion, &clear);
    for (unsigned frame = 0; frame < 64; ++frame) {
        const auto offset = aero_camera_shake_offset(&motion, frame);
        expect(offset.x == 0.0f && offset.y == 0.0f, "shake settles to exactly zero");
    }
    AeroCameraDrive still = hit;
    still.shake_strength = 0.0f;
    still.boosting = 1;
    motion = {};
    for (int i = 0; i < 30; ++i) {
        aero_camera_advance(&motion, &still);
        const auto offset = aero_camera_shake_offset(&motion, unsigned(i));
        expect(offset.x == 0.0f && offset.y == 0.0f, "zero strength never shakes");
    }
}

static void test_aspect() {
    const float standard = 4.0f / 3.0f, wide = 16.0f / 9.0f, ultrawide = 21.0f / 9.0f, double_wide = 32.0f / 9.0f;
    expect(aero_camera_wide_field_of_view(80.0f, standard) == 80.0f &&
           aero_camera_wide_field_of_view(80.0f, wide) == 80.0f, "ordinary displays keep the view");
    const float at_21 = aero_camera_wide_field_of_view(80.0f, ultrawide);
    const float at_32 = aero_camera_wide_field_of_view(80.0f, double_wide);
    expect(at_32 < at_21 && at_21 < 80.0f, "wider displays narrow the vertical view");
    expect(aero_camera_horizontal_field_of_view(at_32, double_wide) <
           aero_camera_horizontal_field_of_view(80.0f, double_wide), "ultrawide scaling limits edge stretch");
    float previous = 0.0f;
    for (float aspect : {standard, wide, ultrawide, double_wide}) {
        const float horizontal =
            aero_camera_horizontal_field_of_view(aero_camera_wide_field_of_view(80.0f, aspect), aspect);
        expect(horizontal >= previous - 0.01f && horizontal < 180.0f, "a wider display never shows less to the sides");
        previous = horizontal;
    }
    for (float aspect : {standard, wide, ultrawide, double_wide}) {
        const float cosine = aero_camera_cull_cosine_for(110.0f, aspect);
        expect(cosine <= 0.5f && cosine > -1.0f, "a wider view never hides more cars than the original game");
    }
}

static void test_roll() {
    const AeroCameraPoint ahead{0, 0, 1}, up{0, 1, 0};
    const AeroCameraPoint banked{std::sin(0.5f), std::cos(0.5f), 0};
    expect(aero_camera_followed_roll(ahead, up, banked, 0.0f) == 0.0f, "no bank follow leaves the horizon");
    const float half = std::fabs(aero_camera_followed_roll(ahead, up, banked, 0.5f));
    const float full = std::fabs(aero_camera_followed_roll(ahead, up, banked, 1.0f));
    expect(half > 0.0f && full > half, "bank follow grows with its strength");
    const auto rolled = aero_camera_roll_up(ahead, up, 0.3f);
    expect(std::fabs(dot(rolled, ahead)) < 1e-5f && std::fabs(dot(rolled, rolled) - 1.0f) < 1e-5f,
           "a rolled up vector stays a unit vector across the view");
}

int main() {
    test_speed();
    test_boost();
    test_limits();
    test_shake();
    test_aspect();
    test_roll();
    return failures != 0;
}

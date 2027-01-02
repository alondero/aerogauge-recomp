#include "aero_craft_light_math.h"

#include <algorithm>
#include <cmath>

#include "aero_course_record_layout.h"

namespace aero::craft_light {

namespace {

constexpr CourseLook kLooks[] = {
    {{150, 84, 34}, {255, 214, 168}, {112, 62, 40}, 1.10f},
    {{30, 132, 150}, {206, 244, 255}, {38, 98, 104}, 1.08f},
    {{156, 30, 110}, {255, 176, 214}, {70, 26, 66}, 1.16f},
    {{74, 76, 170}, {208, 216, 255}, {46, 44, 92}, 1.12f},
    {{162, 40, 46}, {255, 190, 160}, {84, 24, 40}, 1.16f},
    {{24, 104, 168}, {190, 232, 255}, {28, 56, 96}, 1.12f},
};

uint8_t unsigned_byte(float value) {
    return static_cast<uint8_t>(std::lround(clamped(value, 0.0f, 255.0f)));
}

Vector vector_of(const std::array<int8_t, 3>& bytes) {
    return {static_cast<float>(bytes[0]), static_cast<float>(bytes[1]), static_cast<float>(bytes[2])};
}

Color color_of(const std::array<uint8_t, 3>& bytes) {
    return {static_cast<float>(bytes[0]), static_cast<float>(bytes[1]), static_cast<float>(bytes[2])};
}

float brightness(Color color) { return (color.red + color.green + color.blue) / 3; }

Color saturated(Color color) {
    const float grey = brightness(color);
    const auto push = [&](float channel) { return std::clamp(grey + (channel - grey) * 2.0f, 0.0f, 255.0f); };
    return {push(color.red), push(color.green), push(color.blue)};
}

float tint_strength(Color zone, Color course) {
    const float zone_grey = std::max(brightness(zone), 1.0f), course_grey = std::max(brightness(course), 1.0f);
    const float change = std::abs(zone.red / zone_grey - course.red / course_grey) +
                         std::abs(zone.green / zone_grey - course.green / course_grey) +
                         std::abs(zone.blue / zone_grey - course.blue / course_grey);
    return std::clamp(change, 0.0f, 1.0f);
}

struct Mix {
    Color color;
    Vector toward;

    void add(const Glow& glow) {
        if (glow.strength <= 0) return;
        color = {color.red + glow.color.red * glow.strength, color.green + glow.color.green * glow.strength,
                 color.blue + glow.color.blue * glow.strength};
        toward = toward + normalized(glow.toward) * (brightness(glow.color) * glow.strength);
    }
};

Glow turbo_glow(const CraftState& state, float boost) {
    constexpr Color kAmber{255, 138, 44}, kCyan{70, 214, 255};
    const float pulse = 0.82f + 0.18f * std::sin(static_cast<float>(state.clock % 60) * 0.9f);
    return {state.grounded ? kAmber : kCyan, state.forward * -0.9f + state.up * -0.35f, boost * pulse};
}

Glow repair_glow(const CraftState& state) {
    const float pulse = 0.55f + 0.25f * std::sin(static_cast<float>(state.clock % 60) * 0.2094395f);
    return {{40, 255, 90}, state.up * -1.0f, state.repairing ? pulse : 0.0f};
}

}

const CourseLook& course_look(uint32_t course) {
    return kLooks[course < std::size(kLooks) ? course : COURSE_CANYON_RUSH];
}

void ImpactFlash::step(bool touching, Vector normal) {
    if (frames_left_ > 0) --frames_left_;
    if (touching && !touching_) {
        frames_left_ = kFrames;
        toward_ = normalized(normal * -1.0f);
    }
    touching_ = touching;
}

float ImpactFlash::strength() const {
    const float left = static_cast<float>(frames_left_) / kFrames;
    return left * left;
}

bool CraftLight::is_continued_by(const CraftState& state) const {
    constexpr uint32_t kLongestPause = 8;
    return state.course == course_ && state.clock >= clock_ && state.clock - clock_ <= kLongestPause &&
           (state.wrecked || !wrecked_);
}

void CraftLight::step(const CraftState& state) {
    if (!is_continued_by(state)) *this = {};
    course_ = state.course;
    clock_ = state.clock;
    wrecked_ = state.wrecked;
    flash_.step(state.touching, state.contact_normal);
    const float goal = state.boosting ? 1.0f : 0.0f;
    boost_ += std::clamp(goal - boost_, -0.125f, 0.25f);
}

Settings CraftLight::apply(const Settings& base, const CraftState& state) const {
    const CourseLook& look = course_look(state.course);
    Settings lit = base;
    for (size_t i = 0; i < 3; ++i) {
        lit.ambient[i] = unsigned_byte(static_cast<float>(base.ambient[i]) / look.contrast);
        lit.color[i] = unsigned_byte(static_cast<float>(base.color[i]) * look.contrast);
    }

    const Vector key = vector_of(base.direction);
    const Color zone = color_of(base.color), course = color_of(state.course_color);
    Mix mix;
    mix.add({look.rim, {-key.x, std::abs(key.y) * 0.5f, -key.z}, 0.55f});
    mix.add({color_of(base.second_color), vector_of(base.second_direction), 1.0f});
    mix.add({saturated(zone), state.up * -1.0f, 0.5f * tint_strength(zone, course)});
    mix.add(repair_glow(state));
    mix.add(turbo_glow(state, boost_));
    mix.add({{255, 226, 170}, flash_.toward(), flash_.strength()});

    lit.second_color = {unsigned_byte(mix.color.red), unsigned_byte(mix.color.green), unsigned_byte(mix.color.blue)};
    const Vector toward = normalized(mix.toward);
    lit.second_direction = {signed_byte(toward.x), signed_byte(toward.y), signed_byte(toward.z)};
    return lit;
}

LookAt look_at(Vector eye, Vector target, Vector up) {
    const Vector ahead = normalized(target + eye * -1.0f, {0, 0, 1});
    const Vector steady = std::abs(dot(ahead, normalized(up))) > 0.999f
                              ? (std::abs(ahead.x) < 0.9f ? Vector{1, 0, 0} : Vector{0, 0, 1})
                              : up;
    const Vector right = normalized(cross(ahead, steady), {1, 0, 0});
    return {right, normalized(cross(right, ahead))};
}

int8_t signed_byte(float value) {
    return static_cast<int8_t>(std::lround(clamped(value, -1.0f, 1.0f) * 127.0f));
}

ReflectionTexel reflection_texel(int x, int y) {
    const float across = (static_cast<float>(x) + 0.5f) / kReflectionWidth * 2 - 1;
    const float up = 1 - (static_cast<float>(y) + 0.5f) / kReflectionHeight * 2;
    const float edge = std::min(std::sqrt(across * across + up * up), 1.0f);
    const auto band = [&](float center, float width) {
        const float bent = up - center - across * across * 0.12f;
        return std::exp(-bent * bent / (width * width));
    };
    const float sky = std::clamp(up * 1.4f, 0.0f, 1.0f);
    const float fresnel = edge * edge * edge * edge;
    const float glints = band(0.44f, 0.12f) + band(0.72f, 0.05f) * 0.8f;
    const float seams = (x * 7 + y * 3) % 11 == 0 ? 0.85f : 1.0f;
    return {unsigned_byte((0.25f + sky * 0.75f) * 255),
            unsigned_byte((glints * 0.85f + fresnel * 0.5f + sky * 0.12f) * seams * 255)};
}

float reflection_alpha(float distance) {
    constexpr float kFull = 120, kNone = 420;
    return clamped((kNone - distance) / (kNone - kFull), 0.0f, 1.0f);
}

}

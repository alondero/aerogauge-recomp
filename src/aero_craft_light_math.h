#pragma once

#include <array>
#include <cstdint>

#include "aero_vector.h"

namespace aero::craft_light {

struct Color {
    float red = 0, green = 0, blue = 0;
};

struct Glow {
    Color color;
    Vector toward;
    float strength = 0;
};

struct Settings {
    std::array<uint8_t, 3> ambient{}, color{};
    std::array<int8_t, 3> direction{};
    std::array<uint8_t, 3> second_color{};
    std::array<int8_t, 3> second_direction{};
};

struct CourseLook {
    Color rim, sky, ground;
    float contrast;
};

const CourseLook& course_look(uint32_t course);

class ImpactFlash {
public:
    static constexpr int kFrames = 8;

    void step(bool touching, Vector normal);
    float strength() const;
    Vector toward() const { return toward_; }

private:
    int frames_left_ = 0;
    bool touching_ = false;
    Vector toward_;
};

struct CraftState {
    uint32_t course = 0;
    uint32_t clock = 0;
    bool boosting = false, grounded = false, repairing = false, touching = false,
         wrecked = false;
    Vector forward{0, 0, 1}, up{0, 1, 0}, contact_normal;
    std::array<uint8_t, 3> course_color{};
};

class CraftLight {
public:
    void step(const CraftState& state);
    Settings apply(const Settings& base, const CraftState& state) const;

private:
    bool is_continued_by(const CraftState& state) const;

    ImpactFlash flash_;
    float boost_ = 0;
    uint32_t course_ = 0, clock_ = 0;
    bool wrecked_ = false;
};

struct LookAt {
    Vector right, up;
};

LookAt look_at(Vector eye, Vector target, Vector up);
int8_t signed_byte(float value);

inline constexpr int kReflectionWidth = 32;
inline constexpr int kReflectionHeight = 64;

struct ReflectionTexel {
    uint8_t shade, alpha;
};

ReflectionTexel reflection_texel(int x, int y);
float reflection_alpha(float distance);

}

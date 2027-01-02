#include "aero_craft_light_math.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace aero;
using namespace aero::craft_light;

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

static Settings daylight() {
    return {{70, 70, 80}, {230, 225, 210}, {40, 110, 45}, {0, 0, 0}, {0, 0, 0}};
}

static CraftState calm(uint32_t course = 0) {
    CraftState state;
    state.course = course;
    state.course_color = {230, 225, 210};
    return state;
}

static bool same(const Settings& a, const Settings& b) {
    return a.ambient == b.ambient && a.color == b.color && a.direction == b.direction &&
           a.second_color == b.second_color && a.second_direction == b.second_direction;
}

static float span(const std::array<int8_t, 3>& v) {
    return std::sqrt(static_cast<float>(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]));
}

static int brightness(const std::array<uint8_t, 3>& c) { return c[0] + c[1] + c[2]; }

static void check_limits() {
    for (uint32_t course = 0; course < 8; ++course) {
        for (int level : {0, 1, 127, 255}) {
            Settings base;
            base.ambient.fill(static_cast<uint8_t>(level));
            base.color.fill(static_cast<uint8_t>(level));
            base.second_color.fill(static_cast<uint8_t>(level));
            CraftState state = calm(course);
            state.boosting = state.repairing = state.touching = true;
            state.contact_normal = {0, 0, 0};
            state.forward = state.up = {0, 0, 0};
            CraftLight light;
            for (int frame = 0; frame < 20; ++frame) {
                state.clock = static_cast<uint32_t>(frame);
                light.step(state);
                const Settings lit = light.apply(base, state);
                require(std::abs(span(lit.second_direction) - 127) < 2, "a light always has a whole direction");
                for (int i = 0; i < 3; ++i) require(lit.second_direction[i] >= -127, "a direction stays above -128");
            }
        }
    }
    require(signed_byte(2) == 127 && signed_byte(-2) == -127, "direction bytes are limited");
}

static void check_flash() {
    CraftLight light;
    CraftState state = calm();
    const Settings base = daylight();
    light.step(state);
    const Settings before = light.apply(base, state);
    state.touching = true;
    state.contact_normal = {1, 0, 0};
    light.step(state);
    const Settings hit = light.apply(base, state);
    require(brightness(hit.second_color) > brightness(before.second_color) + 200, "an impact flashes");
    require(hit.second_direction[0] < -60, "the flash comes from the wall");
    int previous = brightness(hit.second_color);
    for (int frame = 1; frame < ImpactFlash::kFrames; ++frame) {
        light.step(state);
        const int now = brightness(light.apply(base, state).second_color);
        require(now <= previous, "the flash only fades");
        previous = now;
    }
    light.step(state);
    require(same(light.apply(base, state), before), "the flash returns to the light before it");
    static_assert(ImpactFlash::kFrames >= 6 && ImpactFlash::kFrames <= 10);
}

static void check_turbo() {
    CraftLight light;
    CraftState state = calm(1);
    const Settings base = daylight();
    const Settings before = light.apply(base, state);
    state.boosting = true;
    for (int i = 0; i < 8; ++i) light.step(state);
    const Settings airborne = light.apply(base, state);
    require(airborne.second_color[2] > airborne.second_color[0], "Turbo is cyan in the air");
    require(airborne.second_direction[2] < 0, "Turbo lights the craft from behind");
    state.grounded = true;
    const Settings grounded = light.apply(base, state);
    require(grounded.second_color[0] > grounded.second_color[2], "Turbo is orange on the ground");
    state.boosting = state.grounded = false;
    for (int i = 0; i < 8; ++i) light.step(state);
    require(same(light.apply(base, state), before), "the glow leaves nothing behind");
}

static void check_new_start() {
    const Settings base = daylight();
    CraftState state = calm();
    state.clock = 500;
    const Settings before = CraftLight{}.apply(base, state);
    const auto after = [&](auto change) {
        CraftLight light;
        CraftState busy = state;
        busy.boosting = busy.touching = true;
        busy.contact_normal = {1, 0, 0};
        for (int i = 0; i < 4; ++i) light.step(busy);
        CraftState next = state;
        change(light, next);
        light.step(next);
        CraftState shown = state;
        shown.course = next.course;
        return same(light.apply(base, shown), CraftLight{}.apply(base, shown));
    };
    require(!after([](CraftLight&, CraftState&) {}), "the light fades during a race");
    require(!after([](CraftLight&, CraftState& next) { next.clock += 2; }), "a skipped frame keeps the light");
    require(after([](CraftLight&, CraftState& next) { next.clock = 0; }), "a restart clears the light");
    require(after([](CraftLight&, CraftState& next) { next.clock += 1000; }), "a long gap clears the light");
    require(after([](CraftLight&, CraftState& next) { next.course = 3; }), "a new course clears the light");
    require(after([](CraftLight& light, CraftState& next) {
        next.wrecked = true;
        light.step(next);
        next.wrecked = false;
    }), "a rebuilt craft starts clean");
    require(same(before, CraftLight{}.apply(base, state)), "a new light is calm");
}

static void check_invalid_vectors() {
    const float broken = std::nanf("");
    CraftState state = calm();
    state.boosting = state.repairing = state.touching = true;
    state.forward = state.up = state.contact_normal = {broken, broken, broken};
    CraftLight light;
    light.step(state);
    const Settings lit = light.apply(daylight(), state);
    require(std::abs(span(lit.second_direction) - 127) < 2, "a broken vector still gives a direction");
    require(signed_byte(broken) == 0, "a broken direction is zero");
    require(reflection_alpha(broken) >= 0 && reflection_alpha(broken) <= 1, "a broken distance is limited");
}

static void check_tunnel() {
    const CraftLight light;
    const CraftState state = calm(1);
    Settings neon = daylight();
    const Settings open = light.apply(neon, state);
    neon.color = {255, 127, 63};
    const Settings tunnel = light.apply(neon, state);
    require(tunnel.second_color[0] > open.second_color[0] + 40, "a coloured tunnel saturates the second light");
}

static void check_look_at() {
    const Vector eyes[] = {{0, 0, 0}, {900, 30, -4000}};
    const Vector ways[] = {{0, 0, 1}, {1, 0.2f, -3}, {0, 1, 0}, {0, -1, 0}, {0, 0, 0}, {1e-9f, 0, 0}};
    for (Vector eye : eyes) {
        for (Vector way : ways) {
            const LookAt basis = look_at(eye, eye + way, {0, 1, 0});
            require(std::abs(dot(basis.right, basis.up)) < 1e-5f, "the reflection axes are square");
            require(std::abs(length(basis.right) - 1) < 1e-5f && std::abs(length(basis.up) - 1) < 1e-5f,
                    "the reflection axes have unit length");
        }
    }
}

static void check_reflection_image() {
    const auto alpha = [](int x, int y) { return static_cast<int>(reflection_texel(x, y).alpha); };
    const int middle = alpha(kReflectionWidth / 2, kReflectionHeight / 2);
    int brightest = 0;
    for (int y = 0; y < kReflectionHeight / 2; ++y) brightest = std::max(brightest, alpha(kReflectionWidth / 2, y));
    require(middle < 24, "surfaces that face the camera keep their decals");
    require(brightest > 200, "the horizon glints");
    require(alpha(0, kReflectionHeight / 2) > middle + 60, "edges catch the light");
    require(reflection_alpha(0) == 1 && reflection_alpha(1000) == 0, "distant craft need no reflection");
}

int main() {
    check_limits();
    check_flash();
    check_turbo();
    check_new_start();
    check_invalid_vectors();
    check_tunnel();
    check_look_at();
    check_reflection_image();
    std::puts("PASS enhanced craft lighting: limits, flash, Turbo, tunnels and reflections");
}

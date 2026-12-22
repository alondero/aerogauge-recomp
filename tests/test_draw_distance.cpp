#undef NDEBUG
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "recomp.h"

static float draw_distance = 1.0f;
namespace aero::config {
float draw_distance_scale() { return draw_distance; }
}
extern "C" void guPerspectiveF(uint8_t* rdram, recomp_context* ctx);

namespace {
alignas(8) std::array<uint8_t, 0x10000> ram;
constexpr uint32_t kMatrix = 0x80001000u;
constexpr uint32_t kPerspNorm = 0x80002000u;
constexpr uint32_t kStack = 0x80003000u;
constexpr float kFovy = 55.0f, kAspect = 4.0f / 3.0f, kNear = 5.0f, kFar = 500.0f;

gpr address(uint32_t a) { return static_cast<int32_t>(a); }
uint32_t bits(float value) {
    uint32_t out;
    std::memcpy(&out, &value, sizeof(out));
    return out;
}
void put_float(uint32_t a, float value) {
    uint8_t* rdram = ram.data();
    MEM_W(0, address(a)) = static_cast<int32_t>(bits(value));
}

struct Projection {
    float m[4][4];
    uint16_t persp_norm;

    float ndc_depth(float distance) const {
        return (-distance * m[2][2] + m[3][2]) / (-distance * m[2][3] + m[3][3]);
    }
    float ndc_y(float y, float distance) const {
        return y * m[1][1] / (-distance * m[2][3] + m[3][3]);
    }
    float ndc_x(float x, float distance) const {
        return x * m[0][0] / (-distance * m[2][3] + m[3][3]);
    }
};

Projection project(float near_plane, float far_plane, float scale, bool with_norm = true) {
    ram.fill(0xAA);
    recomp_context ctx{};
    ctx.r4 = address(kMatrix);
    ctx.r5 = with_norm ? address(kPerspNorm) : 0;
    ctx.r6 = static_cast<int32_t>(bits(kFovy));
    ctx.r7 = static_cast<int32_t>(bits(kAspect));
    ctx.r29 = address(kStack);
    put_float(kStack + 0x10, near_plane);
    put_float(kStack + 0x14, far_plane);
    put_float(kStack + 0x18, scale);
    uint8_t* rdram = ram.data();
    guPerspectiveF(rdram, &ctx);

    Projection out{};
    for (int i = 0; i < 16; ++i) {
        const uint32_t raw = static_cast<uint32_t>(MEM_W(i * 4, address(kMatrix)));
        std::memcpy(&out.m[i / 4][i % 4], &raw, sizeof(raw));
    }
    assert(static_cast<uint32_t>(MEM_W(-4, address(kMatrix))) == 0xAAAAAAAAu);
    assert(static_cast<uint32_t>(MEM_W(64, address(kMatrix))) == 0xAAAAAAAAu);
    out.persp_norm = MEM_HU(0, address(kPerspNorm));
    assert(MEM_HU(2, address(kPerspNorm)) == 0xAAAA);
    return out;
}

bool near_to(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

void test_original_distance_projects_the_requested_frustum() {
    draw_distance = 1.0f;
    for (float scale : {1.0f, 3.0f}) {
        const auto p = project(kNear, kFar, scale);
        assert(near_to(p.ndc_depth(kNear), -1.0f, 1e-4f));
        assert(near_to(p.ndc_depth(kFar), 1.0f, 1e-4f));
        const float half_height = 100.0f * 0.52056705f;
        assert(near_to(p.ndc_y(half_height, 100.0f), 1.0f, 1e-4f));
        assert(near_to(p.ndc_x(half_height * kAspect, 100.0f), 1.0f, 1e-4f));
        assert(p.persp_norm == 259);
        assert(near_to(p.m[2][3], -scale, 1e-6f));
    }
}

void test_extended_distance_moves_only_the_far_plane() {
    draw_distance = 1.0f;
    const auto original = project(kNear, kFar, 1.0f);
    draw_distance = 100.0f;
    const auto extended = project(kNear, kFar, 1.0f);
    assert(near_to(extended.ndc_depth(kNear), -1.0f, 1e-4f));
    assert(extended.ndc_depth(kFar) < 0.99f);
    assert(extended.ndc_depth(40000.0f) < 1.0f);
    assert(extended.ndc_depth(60000.0f) > 1.0f);
    assert(extended.ndc_x(30.0f, 100.0f) == original.ndc_x(30.0f, 100.0f));
    assert(extended.ndc_y(30.0f, 100.0f) == original.ndc_y(30.0f, 100.0f));
    assert(extended.persp_norm == original.persp_norm);
}

void test_unlimited_distance_never_reaches_the_far_plane() {
    draw_distance = 0.0f;
    const auto p = project(kNear, kFar, 1.0f);
    assert(near_to(p.ndc_depth(kNear), -1.0f, 1e-4f));
    assert(p.ndc_depth(60000.0f) < 1.0f);
    assert(p.persp_norm == 259);
}

void test_degenerate_planes_and_missing_norm_pointer() {
    draw_distance = 100.0f;
    const auto extended = project(kNear, 0.0f, 1.0f);
    draw_distance = 1.0f;
    const auto original = project(kNear, 0.0f, 1.0f);
    assert(std::memcmp(extended.m, original.m, sizeof(original.m)) == 0);
    assert(project(0.5f, 1.0f, 1.0f).persp_norm == 0xFFFF);
    assert(project(kNear, kFar, 1.0f, false).persp_norm == 0xAAAA);
}
}

int main() {
    test_original_distance_projects_the_requested_frustum();
    test_extended_distance_moves_only_the_far_plane();
    test_unlimited_distance_never_reaches_the_far_plane();
    test_degenerate_planes_and_missing_norm_pointer();
    std::puts("PASS test_draw_distance");
}

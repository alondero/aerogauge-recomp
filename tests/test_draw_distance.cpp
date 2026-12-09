#include <cmath>
#include <cstdint>
#include <cstdio>

#include "../src/aero_draw_distance.h"

static int failures = 0;
#define CHECK(cond, msg)                                                                 \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            std::fprintf(stderr, "FAIL: %s (%s)\n", msg, #cond);                         \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

static bool nearf(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

static const float kFovy = 55.0f, kAspect = 4.0f / 3.0f, kNear = 5.0f, kFar = 500.0f,
                   kScale = 3.0f;

static float eye_distance_at_ndc(const float mf[4][4], float ndc) {
    return (ndc * mf[3][3] - mf[3][2]) / (ndc * mf[2][3] - mf[2][2]);
}

int main() {
    float mf[4][4];
    uint16_t pn = 0;
    aero_gu_perspective_f(mf, &pn, kFovy, kAspect, kNear, kFar, kScale, 1.0f);

    const float cot = std::cos(27.5f * 3.14159265f / 180.0f) /
                      std::sin(27.5f * 3.14159265f / 180.0f);
    CHECK(nearf(mf[0][0], cot / kAspect * kScale, 1e-4f), "m00 = cot/aspect*scale");
    CHECK(nearf(mf[1][1], cot * kScale, 1e-4f), "m11 = cot*scale");
    CHECK(nearf(mf[2][2], (kNear + kFar) / (kNear - kFar) * kScale, 1e-5f),
          "m22 = (n+f)/(n-f)*scale = -3.0606...");
    CHECK(nearf(mf[3][2], 2.0f * kNear * kFar / (kNear - kFar) * kScale, 1e-3f),
          "m32 = 2nf/(n-f)*scale = -30.303...");
    CHECK(mf[2][3] == -1.0f * kScale, "m23 = -scale");
    CHECK(mf[3][3] == 0.0f, "m33 = 0");
    CHECK(mf[0][1] == 0.0f && mf[1][0] == 0.0f && mf[3][0] == 0.0f && mf[3][1] == 0.0f,
          "off-diagonal zeros");
    CHECK(pn == (uint16_t)(131072.0 / 505.0), "perspNorm = 131072/(n+f) = 259");

    float mx[4][4];
    uint16_t pnx = 0;
    aero_gu_perspective_f(mx, &pnx, kFovy, kAspect, kNear, kFar, kScale, 100.0f);
    CHECK(mx[0][0] == mf[0][0] && mx[1][1] == mf[1][1] && mx[2][3] == mf[2][3],
          "fov terms unchanged by far_scale");
    CHECK(nearf(mx[2][2], (5.0f + 50000.0f) / (5.0f - 50000.0f) * kScale, 1e-4f),
          "m22 -> -3.0006 with far*100");
    CHECK(nearf(mx[3][2], 2.0f * 5.0f * 50000.0f / (5.0f - 50000.0f) * kScale, 1e-2f),
          "m32 -> -30.006 with far*100");
    CHECK(std::fabs(mx[2][2]) < 32768.0f && std::fabs(mx[3][2]) < 32768.0f,
          "z terms stay inside s15.16 (guMtxF2L follows)");
    CHECK(pnx == pn, "perspNorm computed from ORIGINAL far (RSP numbers unchanged)");

    CHECK(nearf(eye_distance_at_ndc(mf, 1.0f), kFar, 1.0f),
          "original matrix: the pop wall is the 500-unit far plane");
    const float fog_start = eye_distance_at_ndc(mx, 0.99f);
    const float fog_full = eye_distance_at_ndc(mx, 1.0f);
    CHECK(fog_start > kFar && fog_start < 1500.0f,
          "extended matrix: fog fade starts beyond the ORIGINAL far plane");
    CHECK(fog_full > 45000.0f, "full fog only at the new far plane (invisible pop)");

    float md[4][4];
    uint16_t pnd = 0;
    aero_gu_perspective_f(md, &pnd, kFovy, kAspect, 5.0f, 0.0f, kScale, 100.0f);
    CHECK(nearf(md[2][2], (5.0f + 0.0f) / (5.0f - 0.0f) * kScale, 1e-5f),
          "far<=near left untouched");

    float mi[4][4];
    uint16_t pni = 0;
    aero_gu_perspective_f(mi, &pni, kFovy, kAspect, kNear, kFar, kScale, 0.0f);
    CHECK(nearf(mi[2][2], -1.0f * kScale, 1e-6f), "infinite: m22 = -scale");
    CHECK(nearf(mi[3][2], -2.0f * kNear * kScale, 1e-5f), "infinite: m32 = -2*n*scale");
    CHECK(mi[0][0] == mf[0][0] && mi[1][1] == mf[1][1] && mi[2][3] == mf[2][3],
          "infinite: fov terms unchanged (the matrix still has a valid projection)");

    if (failures == 0) std::puts("PASS test_draw_distance");
    return failures == 0 ? 0 : 1;
}

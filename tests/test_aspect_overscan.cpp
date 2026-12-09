
#include <cstdio>

#include "../lib/rt64/src/common/rt64_common.h"

static RT64::FixedRect make(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry) {
    RT64::FixedRect r;
    r.ulx = ulx; r.uly = uly; r.lrx = lrx; r.lry = lry;
    return r;
}

static int failures = 0;
#define CHECK(cond, msg)                                              \
    do {                                                              \
        if (!(cond)) {                                                \
            std::fprintf(stderr, "FAIL: %s (%s)\n", msg, #cond);      \
            ++failures;                                               \
        }                                                             \
    } while (0)

int main() {
    using RT64::coversWidthWithOverscan;
    const RT64::FixedRect fb = make(0, 0, 1280, 960);

    CHECK(coversWidthWithOverscan(make(0, 0, 1280, 960), fb), "exact cover");
    CHECK(coversWidthWithOverscan(make(-8, 0, 1300, 960), fb), "over cover");
    CHECK(coversWidthWithOverscan(make(64, 32, 1212, 924), fb), "aerogauge overscan");
    CHECK(coversWidthWithOverscan(make(160, 0, 1120, 960), fb), "max symmetric border");
    CHECK(!coversWidthWithOverscan(make(320, 0, 960, 960), fb), "oversized border rejected");
    CHECK(!coversWidthWithOverscan(make(0, 0, 640, 960), fb), "left half rejected");
    CHECK(!coversWidthWithOverscan(make(640, 0, 1280, 960), fb), "right half rejected");
    CHECK(!coversWidthWithOverscan(make(0, 0, 1180, 960), fb), "asymmetric inset rejected");
    CHECK(!coversWidthWithOverscan(make(500, 0, 500, 960), fb), "degenerate rejected");

    if (failures == 0) {
        std::puts("PASS test_aspect_overscan");
        return 0;
    }
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
}

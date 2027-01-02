#include "aero_full_track_culling.h"

#include <cstdio>
#include <cstdlib>

using namespace aero::full_track;

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

static Matrix camera_at(Point eye, float yaw = 0.0f) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    const float across = 1.0f, up = kOriginalAspect;
    Matrix matrix{};
    const Point right{c, 0, -s}, forward{s, 0, c};
    const auto offset = [&](Point axis) { return -(eye.x * axis.x + eye.y * axis.y + eye.z * axis.z); };
    matrix[0] = {right.x * across, 0, forward.x, forward.x};
    matrix[1] = {0, up, 0, 0};
    matrix[2] = {right.z * across, 0, forward.z, forward.z};
    matrix[3] = {offset(right) * across, -eye.y * up, offset(forward) - 10, offset(forward)};
    return matrix;
}

static Hull at(float x, float y, float z, float radius = 1.0f) {
    Box box;
    box.add({x - radius, y - radius, z - radius});
    box.add({x + radius, y + radius, z + radius});
    Matrix still{};
    for (int i = 0; i < 4; ++i) still[i][i] = 1;
    return transformed(box, still);
}

static void check_aspects() {
    const Matrix view = camera_at({0, 0, 0});
    struct Case { float aspect, inside, outside; };
    for (const Case& c : {Case{4.0f / 3.0f, 100, 130}, Case{16.0f / 9.0f, 133, 172}, Case{32.0f / 9.0f, 266, 340}}) {
        const Frustum planes = frustum(view, c.aspect);
        for (float side : {-1.0f, 1.0f}) {
            require(planes.sees(at(side * c.inside, 0, 100)), "the edge of the picture is kept");
            require(!planes.sees(at(side * c.outside, 0, 100)), "scenery beyond the margin is culled");
            require(planes.sees(at(0, side * 75, 100)), "the top and bottom edges are kept");
            require(!planes.sees(at(0, side * 98, 100)), "scenery above and below the margin is culled");
        }
        require(frustum(view, c.aspect, 1.0f).sees(at(c.inside, 0, 100)), "the margin is not needed by the picture");
    }
    require(frustum(view, 1.0f).sees(at(100, 0, 100)), "a narrow window never narrows the original picture");
}

static void check_depth_and_size() {
    const Frustum planes = frustum(camera_at({0, 0, 0}), kOriginalAspect);
    require(!planes.sees(at(0, 0, -50)), "scenery behind the camera is culled");
    require(planes.sees(at(0, 0, -50, 60)), "scenery around the camera is kept");
    require(planes.sees(at(0, 0, 1e6f)), "distance alone never culls");
    require(planes.sees(at(200, 0, 100, 60)), "scenery that crosses an edge is kept");
}

static void check_moved_camera() {
    const Frustum planes = frustum(camera_at({1000, 50, -2000}, 1.5707963f), kOriginalAspect);
    require(planes.sees(at(1500, 50, -2000)), "the view follows the camera");
    require(!planes.sees(at(500, 50, -2000)), "behind follows the camera");
}

static void check_history() {
    ViewHistory history;
    const Hull ahead = at(0, 0, 100), behind = at(0, 0, -100);
    history.advance(frustum(camera_at({0, 0, 0}), kOriginalAspect));
    require(history.sees(ahead) && !history.sees(behind), "the first frame has one view");
    history.advance(frustum(camera_at({0, 0, 0}, 3.1415927f), kOriginalAspect));
    require(history.sees(ahead) && history.sees(behind), "interpolated pictures keep both views");
    history.advance(frustum(camera_at({0, 0, 0}, 3.1415927f), kOriginalAspect));
    require(!history.sees(ahead), "the older view is forgotten");
}

static void check_invalid_cameras() {
    const Hull behind = at(0, 0, -100);
    for (const float value : {std::nanf(""), HUGE_VALF, -HUGE_VALF}) {
        for (auto& row : {0, 1, 2, 3}) {
            Matrix camera = camera_at({0, 0, 0});
            for (float& element : camera[static_cast<size_t>(row)]) element = value;
            require(frustum(camera, kOriginalAspect).sees(behind), "a broken camera hides nothing");
        }
    }
}

static void check_bounds() {
    Box box;
    require(box.empty, "a box starts empty");
    for (const Point point : {Point{-10, 0, 4}, Point{10, 8, 4}, Point{0, 4, -4}}) box.add(point);
    Matrix half{};
    half[0][1] = 0.5f;
    half[1][0] = -0.5f;
    half[2][2] = 0.5f;
    half[3] = {100, 0, 0, 1};
    const Hull hull = transformed(box, half);
    const Box moved = [&] {
        Box result;
        for (const Point corner : hull) result.add(corner);
        return result;
    }();
    require(moved.low.x == 96 && moved.high.x == 100, "the box follows its matrix across");
    require(moved.low.y == -5 && moved.high.y == 5, "the box follows its matrix up");
    require(moved.low.z == -2 && moved.high.z == 2, "the box follows its matrix ahead");
}

int main() {
    check_aspects();
    check_depth_and_size();
    check_moved_camera();
    check_history();
    check_invalid_cameras();
    check_bounds();
    std::puts("PASS full track culling: aspects, depth, camera motion and bounds");
}

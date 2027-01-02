#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace aero::full_track {

using Matrix = std::array<std::array<float, 4>, 4>;

struct Point {
    float x = 0, y = 0, z = 0;
};

using Hull = std::array<Point, 8>;

struct Box {
    Point low, high;
    bool empty = true;

    void add(Point point) {
        if (empty) {
            low = high = point;
            empty = false;
            return;
        }
        low = {std::min(low.x, point.x), std::min(low.y, point.y), std::min(low.z, point.z)};
        high = {std::max(high.x, point.x), std::max(high.y, point.y), std::max(high.z, point.z)};
    }
};

struct Plane {
    Point normal;
    float distance = 0;

    float above(Point point) const {
        return normal.x * point.x + normal.y * point.y + normal.z * point.z + distance;
    }
};

inline constexpr float kOriginalAspect = 4.0f / 3.0f;
inline constexpr float kFrustumMargin = 1.25f;

enum FrustumPlane { PLANE_LEFT, PLANE_RIGHT, PLANE_BOTTOM, PLANE_TOP, PLANE_CAMERA, PLANE_COUNT };

struct Frustum {
    std::array<Plane, PLANE_COUNT> planes;

    bool sees(const Hull& hull) const {
        return std::all_of(planes.begin(), planes.end(), [&](const Plane& plane) {
            return std::any_of(hull.begin(), hull.end(), [&](Point corner) { return plane.above(corner) >= 0; });
        });
    }
};

inline Plane clip_plane(const Matrix& view_projection, float w, float x, float y) {
    const auto row = [&](int i) {
        return view_projection[i][3] * w + view_projection[i][0] * x + view_projection[i][1] * y;
    };
    const Point normal{row(0), row(1), row(2)};
    const float length = std::sqrt(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);
    const float distance = row(3) / length;
    if (!(length > 0) || !std::isfinite(length) || !std::isfinite(distance)) return {{}, 0};
    return {{normal.x / length, normal.y / length, normal.z / length}, distance};
}

inline Frustum frustum(const Matrix& view_projection, float output_aspect, float margin = kFrustumMargin) {
    const float across = std::max(output_aspect / kOriginalAspect, 1.0f) * margin;
    return {{
        clip_plane(view_projection, across, 1, 0),
        clip_plane(view_projection, across, -1, 0),
        clip_plane(view_projection, margin, 0, 1),
        clip_plane(view_projection, margin, 0, -1),
        clip_plane(view_projection, 1, 0, 0),
    }};
}

inline Hull transformed(const Box& box, const Matrix& world) {
    Hull hull;
    for (unsigned i = 0; i < hull.size(); ++i) {
        const float x = i & 1 ? box.high.x : box.low.x, y = i & 2 ? box.high.y : box.low.y;
        const float z = i & 4 ? box.high.z : box.low.z;
        const auto axis = [&](int j) { return x * world[0][j] + y * world[1][j] + z * world[2][j] + world[3][j]; };
        hull[i] = {axis(0), axis(1), axis(2)};
    }
    return hull;
}

struct ViewHistory {
    Frustum current, previous;
    bool started = false;

    void advance(const Frustum& next) {
        previous = started ? current : next;
        current = next;
        started = true;
    }

    bool sees(const Hull& hull) const { return current.sees(hull) || previous.sees(hull); }
};

}

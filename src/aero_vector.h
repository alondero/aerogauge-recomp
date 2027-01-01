#pragma once

#include <cmath>

namespace aero {

struct Vector {
    float x = 0, y = 0, z = 0;
};

inline Vector operator+(Vector a, Vector b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vector operator-(Vector a, Vector b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vector operator*(Vector a, float factor) { return {a.x * factor, a.y * factor, a.z * factor}; }
inline float dot(Vector a, Vector b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(Vector v) { return std::sqrt(dot(v, v)); }

inline Vector cross(Vector a, Vector b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline Vector normalized(Vector v, Vector fallback = {0, 1, 0}) {
    const float size = length(v);
    return std::isfinite(size) && size > 1e-6f ? v * (1.0f / size) : fallback;
}

}

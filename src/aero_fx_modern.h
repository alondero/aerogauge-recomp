#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "aero_vector.h"

namespace aero::fx {

struct Color {
    float red = 0, green = 0, blue = 0;
};

enum class Quality { Original, Enhanced, High };

struct Budget {
    int ribbon_points, wingtip_points, sparks_per_hit, sparks_per_scrape, spray_per_step, sparks, spray;
};

Budget budget(Quality quality);

inline constexpr int kCars = 8;
inline constexpr int kPairs = 2;

struct CarInput {
    bool visible = false, grounded = false, boosting = false, touching = false, over_water = false;
    float thrust = 0, speed = 0, bank = 0;
    Vector position, side{1, 0, 0}, up{0, 1, 0}, forward{0, 0, 1};
    std::array<Vector, kPairs> nozzles, wingtips;
    Vector contact_normal{0, 1, 0}, ground, ground_normal{0, 1, 0};
    Vector water;
    float spray_width = 0;
};

struct TrailPoint {
    Vector position;
    Color color;
    float strength = 0;
    float width = 0;
};

class Trail {
public:
    void resize(int capacity);
    void clear() { points_.clear(); }
    void push(const TrailPoint& point, float furthest);
    int capacity() const { return capacity_; }
    int size() const { return static_cast<int>(points_.size()); }
    bool lit() const;
    const TrailPoint& at(int age) const { return points_[static_cast<size_t>(age < size() ? age : size() - 1)]; }
    float alpha(int age) const;

private:
    int capacity_ = 0;
    std::vector<TrailPoint> points_;
};

struct Spark {
    Vector position, velocity, ground, ground_normal;
    int age = 0, life = 0;
    float heat = 1;
};

struct Droplet {
    Vector position, velocity;
    int age = 0, life = 0;
    float size = 0, growth = 0, strength = 0, floor = 0;
};

struct Vertex {
    Vector position;
    float across = 0, along = 0;
    Color color;
    float alpha = 0;
};

enum class Shape { Strip, Quads };
enum class Image { Streak, Mist };

struct Group {
    uint32_t id;
    Shape shape;
    Image image;
    uint32_t first, count;
};

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<Group> groups;
    uint32_t triangles() const;
};

class World {
public:
    void set_quality(Quality quality);
    Quality quality() const { return quality_; }
    void clear();
    void step(const std::array<CarInput, kCars>& cars, uint32_t clock);
    Mesh mesh(Vector eye, Vector ahead) const;

    const Trail& ribbon(int car, int nozzle) const { return cars_[car].ribbons[nozzle]; }
    const Trail& vortex(int car, int tip) const { return cars_[car].vortices[tip]; }
    const std::vector<Spark>& sparks() const { return sparks_; }
    const std::vector<Droplet>& spray() const { return spray_; }

private:
    struct CarEffects {
        std::array<Trail, kPairs> ribbons, vortices;
        Vector last_position, velocity;
        bool seen = false, touching = false;
        float boost = 0, air = 0, load = 0;
        void clear();
    };

    void step_car(CarEffects& effects, const CarInput& car, int steps);
    void emit_sparks(const CarEffects& effects, const CarInput& car, int count);
    void emit_spray(const CarEffects& effects, const CarInput& car);
    void step_sparks();
    void step_spray();
    float random();
    float around() { return random() * 2 - 1; }

    Quality quality_ = Quality::Original;
    std::array<CarEffects, kCars> cars_;
    std::vector<Spark> sparks_;
    std::vector<Droplet> spray_;
    size_t next_spark_ = 0, next_droplet_ = 0;
    uint32_t clock_ = 0, seed_ = 0x2545F491;
    bool started_ = false;
};

inline constexpr float kUnitsPerStep = 1.0f / 8.0f;
inline constexpr uint32_t kImageSize = 32;

struct Encoding {
    std::vector<uint32_t> commands, vertices;
};

inline constexpr uint32_t kMatrixGroup = 0x6400000C;
inline constexpr uint32_t kPopMatrixGroup = 0x6400000D;
inline constexpr uint32_t kMovingVertices = 1u | 1u << 3 | 1u << 13;

Encoding encode(const Mesh& mesh, Vector eye, int view, uint32_t vertex_address, uint32_t matrix_address);
std::vector<uint32_t> images();

}

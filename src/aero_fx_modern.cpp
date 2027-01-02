#include "aero_fx_modern.h"

#include <algorithm>
#include <cmath>

#include "aero_gfx_commands.h"

namespace aero::fx {
namespace {

constexpr Color kAmber{255, 126, 34}, kCyan{64, 220, 255}, kPlasma{150, 200, 255}, kBoostAmber{255, 190, 96};
constexpr Color kVortex{196, 236, 255}, kMist{206, 232, 240};
constexpr float kFurthestStep = 120;
constexpr float kFurthestView = 3600;
constexpr uint32_t kFirstId = 0x0AE60000;
constexpr uint32_t kIdsPerCar = 2 * kPairs;
constexpr uint32_t kSparkId = kFirstId + kCars * kIdsPerCar;
constexpr uint32_t kSprayId = kSparkId + 1;
constexpr uint32_t kIdsPerView = 0x100;

Color mixed(Color a, Color b, float amount) {
    return {a.red + (b.red - a.red) * amount, a.green + (b.green - a.green) * amount,
            a.blue + (b.blue - a.blue) * amount};
}

float unit(float value) { return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.0f; }

float approach(float value, float goal, float step) { return value + std::clamp(goal - value, -step, step); }

float lens_fade(float distance) { return unit((distance - 8) / 22); }

float view_fade(float distance) { return unit((kFurthestView - distance) / 800); }

}

Budget budget(Quality quality) {
    switch (quality) {
        case Quality::Enhanced: return {16, 12, 24, 3, 3, 120, 96};
        case Quality::High: return {24, 16, 48, 6, 6, 192, 160};
        default: return {};
    }
}

void Trail::resize(int capacity) {
    capacity_ = capacity;
    points_.clear();
    if (capacity == 0) points_.shrink_to_fit();
    else points_.reserve(static_cast<size_t>(capacity) + 1);
}

void Trail::push(const TrailPoint& point, float furthest) {
    if (capacity_ == 0) return;
    if (!is_finite(point.position)) return clear();
    if (!points_.empty() && length(point.position - points_.front().position) > furthest) clear();
    points_.insert(points_.begin(), point);
    if (size() > capacity_) points_.pop_back();
}

bool Trail::lit() const {
    return std::any_of(points_.begin(), points_.end(), [](const TrailPoint& point) { return point.strength > 0.01f; });
}

float Trail::alpha(int age) const {
    if (capacity_ < 2 || age >= size()) return 0;
    const float left = 1 - static_cast<float>(age) / static_cast<float>(capacity_ - 1);
    return std::pow(std::max(left, 0.0f), 1.5f) * at(age).strength;
}

uint32_t Mesh::triangles() const {
    uint32_t total = 0;
    for (const Group& group : groups) total += group.shape == Shape::Strip ? group.count - 2 : group.count / 2;
    return total;
}

void World::CarEffects::clear() {
    for (Trail& trail : ribbons) trail.clear();
    for (Trail& trail : vortices) trail.clear();
    velocity = {};
    seen = touching = false;
    boost = air = load = 0;
}

void World::set_quality(Quality quality) {
    if (quality == quality_) return;
    quality_ = quality;
    const Budget limits = budget(quality);
    for (CarEffects& car : cars_) {
        car.clear();
        for (Trail& trail : car.ribbons) trail.resize(limits.ribbon_points);
        for (Trail& trail : car.vortices) trail.resize(limits.wingtip_points);
    }
    sparks_.assign(static_cast<size_t>(limits.sparks), {});
    spray_.assign(static_cast<size_t>(limits.spray), {});
    sparks_.shrink_to_fit();
    spray_.shrink_to_fit();
    next_spark_ = next_droplet_ = 0;
    started_ = false;
}

void World::clear() {
    for (CarEffects& car : cars_) car.clear();
    std::fill(sparks_.begin(), sparks_.end(), Spark{});
    std::fill(spray_.begin(), spray_.end(), Droplet{});
    started_ = false;
}

float World::random() {
    seed_ ^= seed_ << 13;
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    return static_cast<float>(seed_ >> 8) / static_cast<float>(1u << 24);
}

void World::step(const std::array<CarInput, kCars>& cars, uint32_t clock) {
    constexpr uint32_t kLongestPause = 8;
    if (quality_ == Quality::Original) return;
    if (started_ && clock == clock_) return;
    if (started_ && (clock < clock_ || clock - clock_ > kLongestPause)) clear();
    const int steps = started_ ? static_cast<int>(clock - clock_) : 1;
    clock_ = clock;
    started_ = true;
    for (int i = 0; i < steps; ++i) {
        step_sparks();
        step_spray();
    }
    for (int i = 0; i < kCars; ++i) step_car(cars_[i], cars[i], steps);
}

void World::step_car(CarEffects& effects, const CarInput& car, int steps) {
    const float furthest = kFurthestStep * static_cast<float>(steps);
    if (!car.visible || !is_finite(car.position)) return effects.clear();
    if (effects.seen && length(car.position - effects.last_position) > furthest) effects.clear();
    effects.velocity = effects.seen ? (car.position - effects.last_position) * (1.0f / static_cast<float>(steps)) : Vector{};
    effects.last_position = car.position;
    effects.seen = true;

    effects.boost = approach(effects.boost, car.boosting ? 1.0f : 0.0f, 0.12f * static_cast<float>(steps));
    effects.air = approach(effects.air, car.grounded ? 0.0f : 1.0f, 0.08f * static_cast<float>(steps));
    const float wanted = unit((car.speed - 300) / 300) * unit((std::abs(car.bank) - 7) / 16 + (car.grounded ? 0.0f : 0.3f));
    effects.load = approach(effects.load, wanted, 0.1f * static_cast<float>(steps));

    const Color idle = mixed(kAmber, kCyan, effects.air);
    const Color fired = mixed(kBoostAmber, kPlasma, effects.air);
    const float pace = unit((car.speed - 60) / 260);
    const float glow = unit(car.thrust) * pace * (0.62f + 0.38f * effects.boost);
    const float flicker = 0.88f + 0.12f * random();
    for (int i = 0; i < kPairs; ++i) {
        effects.ribbons[i].push({car.nozzles[i], mixed(idle, fired, effects.boost), glow * flicker,
                                 0.85f + 0.95f * effects.boost}, furthest);
        effects.vortices[i].push({car.wingtips[i], kVortex, effects.load * 0.42f, 0.4f}, furthest);
    }

    const Budget limits = budget(quality_);
    const bool has_shape = is_finite(car.forward) && is_finite(car.up) && is_finite(car.side) && std::isfinite(car.spray_width);
    if (car.touching && has_shape) {
        const int streaks = effects.touching ? limits.sparks_per_scrape * steps : limits.sparks_per_hit;
        if (car.speed > 20) emit_sparks(effects, car, streaks);
    }
    effects.touching = car.touching;
    if (car.over_water && has_shape && is_finite(car.water) && car.speed > 80) {
        for (int i = 0; i < steps; ++i) emit_spray(effects, car);
    }
}

void World::emit_sparks(const CarEffects& effects, const CarInput& car, int count) {
    const Vector normal = normalized(car.contact_normal);
    const Vector along = effects.velocity - normal * std::min(dot(effects.velocity, normal), 0.0f) * 1.6f;
    const float pace = std::clamp(length(along) * 0.14f, 0.6f, 3.2f);
    const Vector contact = car.position - normal * car.spray_width;
    for (int i = 0; i < count; ++i) {
        Spark& spark = sparks_[next_spark_];
        next_spark_ = (next_spark_ + 1) % sparks_.size();
        spark.position = contact + car.forward * (around() * 7) + car.up * (around() * 2);
        spark.velocity = along * (0.45f + 0.45f * random()) + normal * (pace * (0.15f + 0.75f * random())) +
                         car.up * (pace * (0.15f + 0.8f * random())) + car.side * (pace * 0.35f * around());
        spark.ground = car.ground;
        spark.ground_normal = normalized(car.ground_normal);
        spark.age = 0;
        spark.life = 12 + static_cast<int>(random() * 20);
        spark.heat = 0.6f + 0.4f * random();
    }
}

void World::emit_spray(const CarEffects& effects, const CarInput& car) {
    const Budget limits = budget(quality_);
    const float pace = unit((car.speed - 80) / 500);
    for (int i = 0; i < limits.spray_per_step; ++i) {
        const float side = i % 2 == 0 ? 1.0f : -1.0f;
        const bool mist = i % 3 == 2;
        Droplet& drop = spray_[next_droplet_];
        next_droplet_ = (next_droplet_ + 1) % spray_.size();
        drop.position = car.water + car.side * (side * car.spray_width * (0.55f + 0.5f * random())) -
                        car.forward * (3 + 6 * random());
        drop.velocity = effects.velocity * (mist ? 0.12f : 0.3f) +
                        car.side * (side * (0.12f + 0.3f * random()) * (0.5f + pace)) +
                        car.up * ((mist ? 0.35f : 0.75f) * (0.4f + pace) * (0.6f + 0.8f * random()));
        drop.age = 0;
        drop.life = mist ? 26 : 18 + static_cast<int>(random() * 10);
        drop.size = mist ? 1.6f : 0.55f;
        drop.growth = mist ? 0.34f : 0.1f;
        drop.strength = (mist ? 0.2f : 0.5f) * (0.35f + 0.65f * pace);
        drop.floor = car.water.y;
    }
}

void World::step_sparks() {
    constexpr float kGravity = 0.085f, kBounce = 0.42f, kDrag = 0.985f;
    for (Spark& spark : sparks_) {
        if (spark.age >= spark.life) continue;
        if (++spark.age >= spark.life) continue;
        spark.velocity = spark.velocity * kDrag;
        spark.velocity.y -= kGravity;
        spark.position = spark.position + spark.velocity;
        const float below = dot(spark.position - spark.ground, spark.ground_normal);
        const float falling = dot(spark.velocity, spark.ground_normal);
        if (below < 0 && below > -12 && falling < 0) {
            spark.position = spark.position - spark.ground_normal * below;
            spark.velocity = spark.velocity - spark.ground_normal * (falling * (1 + kBounce));
        }
    }
}

void World::step_spray() {
    constexpr float kGravity = 0.045f;
    for (Droplet& drop : spray_) {
        if (drop.age >= drop.life) continue;
        ++drop.age;
        drop.velocity = drop.velocity * 0.96f;
        drop.velocity.y -= kGravity;
        drop.position = drop.position + drop.velocity;
        drop.size += drop.growth;
        if (drop.position.y < drop.floor) drop.age = drop.life;
    }
}

namespace {

struct Painter {
    Mesh& mesh;
    Vector eye, ahead;

    void trail(const Trail& trail, uint32_t id) {
        const float distance = length(trail.at(0).position - eye);
        if (trail.size() < 2 || !trail.lit() || distance > kFurthestView) return;
        const uint32_t first = static_cast<uint32_t>(mesh.vertices.size());
        const int last = trail.capacity() - 1;
        for (int age = 0; age <= last; ++age) {
            const TrailPoint& point = trail.at(age);
            const Vector newer = trail.at(std::max(age - 1, 0)).position, older = trail.at(age + 1).position;
            const Vector sight = point.position - eye;
            const Vector across = normalized(cross(newer - older, sight), {1, 0, 0});
            const float old = static_cast<float>(age) / static_cast<float>(last);
            const float width = age < trail.size() ? point.width * (0.55f + 1.1f * std::sqrt(old) * (1 - old) + 0.25f * old) : 0;
            const float alpha = trail.alpha(age) * lens_fade(length(sight)) * view_fade(distance);
            const Color color = mixed(point.color, {point.color.red * 0.55f, point.color.green * 0.35f, point.color.blue * 0.6f}, old);
            mesh.vertices.push_back({point.position + across * width, 0, old * 4, color, alpha});
            mesh.vertices.push_back({point.position - across * width, 1, old * 4, color, alpha});
        }
        mesh.groups.push_back({id, Shape::Strip, Image::Streak, first, static_cast<uint32_t>(mesh.vertices.size()) - first});
    }

    void quad(Vector low, Vector high, Vector across, Color color, float alpha) {
        mesh.vertices.push_back({low + across, 0, 0, color, alpha});
        mesh.vertices.push_back({low - across, 1, 0, color, alpha});
        mesh.vertices.push_back({high + across, 0, 1, color, alpha});
        mesh.vertices.push_back({high - across, 1, 1, color, alpha});
    }

    void spark(const Spark& spark) {
        const Vector sight = spark.position - eye;
        const float distance = length(sight);
        const bool shown = spark.age > 0 && spark.age < spark.life && distance < kFurthestView;
        const float left = shown ? 1 - static_cast<float>(spark.age) / static_cast<float>(spark.life) : 0;
        const float speed = length(spark.velocity);
        const Vector tail = spark.velocity * (speed > 0 ? std::min(1.3f, 7 / speed) : 0);
        const Vector across = normalized(cross(spark.velocity, sight), {1, 0, 0}) * (shown ? 0.13f + 0.1f * left : 0);
        const Color color = mixed({255, 70, 16}, {255, 226, 150}, unit(left * spark.heat * 1.2f));
        quad(spark.position - tail, spark.position, across, color, unit(left * 1.8f) * lens_fade(distance));
    }

    void droplet(const Droplet& drop, Vector right, Vector up) {
        const float distance = length(drop.position - eye);
        const bool shown = drop.age > 0 && drop.age < drop.life && distance < kFurthestView;
        const float left = shown ? 1 - static_cast<float>(drop.age) / static_cast<float>(drop.life) : 0;
        const float size = shown ? drop.size : 0;
        quad(drop.position - up * size, drop.position + up * size, right * size, kMist,
             left * drop.strength * lens_fade(distance));
    }

    template <class Particles, class Draw>
    void cloud(const Particles& particles, uint32_t id, Image image, Draw draw) {
        const bool any = std::any_of(particles.begin(), particles.end(), [](const auto& p) { return p.age < p.life; });
        if (!any) return;
        const uint32_t first = static_cast<uint32_t>(mesh.vertices.size());
        for (const auto& particle : particles) draw(particle);
        mesh.groups.push_back({id, Shape::Quads, image, first, static_cast<uint32_t>(mesh.vertices.size()) - first});
    }
};

}

Mesh World::mesh(Vector eye, Vector ahead) const {
    Mesh result;
    if (quality_ == Quality::Original || !started_) return result;
    Painter painter{result, eye, normalized(ahead, {0, 0, 1})};
    for (int car = 0; car < kCars; ++car) {
        const uint32_t id = kFirstId + static_cast<uint32_t>(car) * kIdsPerCar;
        for (int i = 0; i < kPairs; ++i) {
            const Trail& ribbon = cars_[car].ribbons[i];
            const Trail& vortex = cars_[car].vortices[i];
            if (ribbon.size() != 0) painter.trail(ribbon, id + static_cast<uint32_t>(i));
            if (vortex.size() != 0) painter.trail(vortex, id + kPairs + static_cast<uint32_t>(i));
        }
    }
    const Vector right = normalized(cross(painter.ahead, {0, 1, 0}), {1, 0, 0});
    const Vector up = normalized(cross(right, painter.ahead));
    painter.cloud(spray_, kSprayId, Image::Mist, [&](const Droplet& drop) { painter.droplet(drop, right, up); });
    painter.cloud(sparks_, kSparkId, Image::Streak, [&](const Spark& spark) { painter.spark(spark); });
    return result;
}

namespace {

constexpr uint32_t kVertexWords = 4;
constexpr uint32_t kVertexBytes = kVertexWords * 4;
constexpr uint32_t kLoadedVertices = 32;

struct Commands {
    std::vector<uint32_t>& words;

    void add(uint32_t first, uint32_t second) {
        words.push_back(first);
        words.push_back(second);
    }

    void group(uint32_t id) {
        add(kMatrixGroup, id);
        add(kMovingVertices, 0);
    }

    void end_group() {
        add(kPopMatrixGroup, 1);
    }

    void load(uint32_t address, uint32_t count) { add(GFX_LOAD_VERTICES(count), address); }

    void faces(const std::vector<uint32_t>& corners) {
        for (size_t i = 0; i + 3 <= corners.size(); i += 6) {
            const uint32_t first = TRIANGLE_CORNERS_WORD(corners[i], corners[i + 1], corners[i + 2]);
            if (i + 6 > corners.size()) {
                add(GFX_TRIANGLE, first);
            } else {
                add(GFX_TWO_TRIANGLES | first, TRIANGLE_CORNERS_WORD(corners[i + 3], corners[i + 4], corners[i + 5]));
            }
        }
    }
};

uint32_t byte(float value) { return static_cast<uint32_t>(std::lround(clamped(value, 0.0f, 255.0f))); }

uint32_t half(float value) {
    return static_cast<uint32_t>(std::lround(clamped(value, -32768.0f, 32767.0f))) & 0xFFFF;
}

void put_vertex(std::vector<uint32_t>& out, const Vertex& vertex, Vector eye) {
    constexpr float kTexel = 32;
    const Vector near = (vertex.position - eye) * (1 / kUnitsPerStep);
    const float span = static_cast<float>(kImageSize - 1) * kTexel;
    out.push_back(half(near.x) << 16 | half(near.y));
    out.push_back(half(near.z) << 16);
    out.push_back(half(vertex.across * span) << 16 | half(vertex.along * span));
    out.push_back(aero_rgba(byte(vertex.color.red), byte(vertex.color.green), byte(vertex.color.blue),
                            byte(vertex.alpha * 255)));
}

void put_strip(Commands& out, uint32_t address, uint32_t count) {
    for (uint32_t first = 0; first + 2 < count; first += kLoadedVertices - 2) {
        const uint32_t loaded = std::min(count - first, kLoadedVertices);
        std::vector<uint32_t> corners;
        for (uint32_t i = 0; i + 3 < loaded; i += 2) corners.insert(corners.end(), {i, i + 1, i + 2, i + 1, i + 3, i + 2});
        out.load(address + first * kVertexBytes, loaded);
        out.faces(corners);
    }
}

void put_quads(Commands& out, uint32_t address, uint32_t count) {
    for (uint32_t first = 0; first < count; first += kLoadedVertices) {
        const uint32_t loaded = std::min(count - first, kLoadedVertices);
        std::vector<uint32_t> corners;
        for (uint32_t i = 0; i < loaded; i += 4) corners.insert(corners.end(), {i, i + 1, i + 2, i + 1, i + 3, i + 2});
        out.load(address + first * kVertexBytes, loaded);
        out.faces(corners);
    }
}

}

Encoding encode(const Mesh& mesh, Vector eye, int view, uint32_t vertex_address, uint32_t matrix_address) {
    Encoding result;
    result.vertices.reserve(mesh.vertices.size() * kVertexWords);
    for (const Vertex& vertex : mesh.vertices) put_vertex(result.vertices, vertex, eye);
    Commands out{result.commands};
    for (const Group& group : mesh.groups) {
        const uint32_t address = vertex_address + group.first * kVertexBytes;
        out.add(GFX_TEXTURE_TILE_ON(group.image == Image::Mist ? 1 : 0), TEXTURE_SCALE_FULL);
        out.group(group.id + static_cast<uint32_t>(view) * kIdsPerView);
        out.add(GFX_LOAD_MATRIX, matrix_address);
        if (group.shape == Shape::Strip) put_strip(out, address, group.count);
        else put_quads(out, address, group.count);
        out.end_group();
    }
    return result;
}

std::vector<uint32_t> images() {
    const auto grain = [](uint32_t x, uint32_t y) {
        uint32_t hash = x * 374761393u + y * 668265263u;
        hash = (hash ^ hash >> 13) * 1274126177u;
        return static_cast<float>((hash ^ hash >> 16) & 0xFF) / 255.0f;
    };
    const auto streak = [&](uint32_t x, uint32_t y) {
        const float across = (static_cast<float>(x) + 0.5f) / kImageSize * 2 - 1;
        const float core = std::exp(-across * across * 26);
        const float glow = std::exp(-across * across * 5.5f) * (1 - std::abs(across));
        const float torn = 0.78f + 0.22f * grain(x / 2, y / 6);
        return byte(core * 235) << 8 | byte(std::min(core * 0.9f + glow * 0.75f * torn, 1.0f) * 255);
    };
    const auto mist = [&](uint32_t x, uint32_t y) {
        const float across = (static_cast<float>(x) + 0.5f) / kImageSize * 2 - 1;
        const float up = (static_cast<float>(y) + 0.5f) / kImageSize * 2 - 1;
        const float round = std::max(1 - std::sqrt(across * across + up * up), 0.0f);
        const float broken = 0.45f + 0.55f * grain(x / 3, y / 3);
        const float fleck = grain(x / 2 + 91, y / 2 + 17) > 0.9f ? 0.5f : 0.0f;
        return byte(fleck * 255) << 8 | byte(std::min(round * (broken + fleck), 1.0f) * 255);
    };
    std::vector<uint32_t> words;
    const auto add = [&](const auto& texel) {
        for (uint32_t y = 0; y < kImageSize; ++y)
            for (uint32_t x = 0; x < kImageSize; x += 2) words.push_back(texel(x, y) << 16 | texel(x + 1, y));
    };
    add(streak);
    add(mist);
    return words;
}

}

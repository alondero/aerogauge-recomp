#include "aero_hud_canvas.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace aero::hud {
namespace {

constexpr int kGrimeSize = 512;
constexpr float kGrimeUnits = 460.0f;
constexpr float kDesignFontSize = 16.0f;
constexpr float kPi = 3.14159265f;

class Noise {
public:
    explicit Noise(uint32_t seed) : state_(seed * 2654435761u + 1u) {}
    float next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return float(state_ >> 8) / float(1u << 24);
    }

private:
    uint32_t state_;
};

struct GrimePixel {
    float shade = 0.0f;
    float alpha = 0.0f;
};

using GrimeMap = std::vector<GrimePixel>;

void stain(GrimeMap& map, float x, float y, float shade, float alpha) {
    const int column = int(x) & (kGrimeSize - 1);
    const int row = int(y) & (kGrimeSize - 1);
    GrimePixel& pixel = map[size_t(row * kGrimeSize + column)];
    const float total = alpha + pixel.alpha * (1.0f - alpha);
    if (total <= 0.0f) return;
    pixel.shade = (shade * alpha + pixel.shade * pixel.alpha * (1.0f - alpha)) / total;
    pixel.alpha = total;
}

void add_blotches(GrimeMap& map, Noise& noise) {
    for (int blotch = 0; blotch < 190; ++blotch) {
        const float x = noise.next() * kGrimeSize;
        const float y = noise.next() * kGrimeSize;
        const float radius = 4.0f + noise.next() * 22.0f;
        const float strength = 0.06f + noise.next() * 0.16f;
        for (int speck = 0; speck < int(radius * radius); ++speck) {
            const float turn = noise.next() * 2.0f * kPi;
            const float reach = noise.next() * radius;
            stain(map, x + std::cos(turn) * reach + kGrimeSize, y + std::sin(turn) * reach * 0.6f + kGrimeSize, 0.0f,
                  strength);
        }
    }
}

void add_drips(GrimeMap& map, Noise& noise) {
    for (int drip = 0; drip < 70; ++drip) {
        const float x = noise.next() * kGrimeSize;
        const float y = noise.next() * kGrimeSize;
        const float length = 20.0f + noise.next() * 70.0f;
        for (float step = 0.0f; step < length; step += 1.0f) {
            stain(map, x, y + step, 0.0f, 0.3f * (1.0f - step / length) * noise.next());
        }
    }
}

void add_scratches(GrimeMap& map, Noise& noise) {
    for (int scratch = 0; scratch < 170; ++scratch) {
        float x = noise.next() * kGrimeSize + kGrimeSize;
        float y = noise.next() * kGrimeSize + kGrimeSize;
        const float turn = -0.7f + (noise.next() - 0.5f) * 0.9f;
        const float length = 6.0f + noise.next() * noise.next() * 90.0f;
        const float strength = 0.15f + noise.next() * 0.45f;
        for (float step = 0.0f; step < length; step += 0.7f) {
            stain(map, x + std::cos(turn) * step, y + std::sin(turn) * step, 1.0f,
                  strength * std::sin(kPi * step / length));
        }
    }
}

std::vector<Rml::byte> grime_pixels() {
    GrimeMap map(size_t(kGrimeSize) * kGrimeSize);
    Noise noise(1997);
    add_blotches(map, noise);
    add_drips(map, noise);
    add_scratches(map, noise);
    std::vector<Rml::byte> pixels;
    pixels.reserve(map.size() * 4);
    for (const GrimePixel& pixel : map) {
        const float alpha = std::clamp(pixel.alpha, 0.0f, 1.0f) * 255.0f;
        const auto level = [&](float tint) { return Rml::byte(pixel.shade * tint * alpha); };
        pixels.insert(pixels.end(), {level(0.72f), level(0.88f), level(0.84f), Rml::byte(alpha)});
    }
    return pixels;
}

const std::vector<Rml::byte>& shared_grime() {
    static const std::vector<Rml::byte> pixels = grime_pixels();
    return pixels;
}

Point around(Point center, float radius, float turn) {
    return {center.x + std::cos(turn) * radius, center.y - std::sin(turn) * radius};
}

Point normal_of(Point from, Point to) {
    const Point along = to - from;
    const float length = std::max(std::hypot(along.x, along.y), 1e-4f);
    return {-along.y / length, along.x / length};
}

}

Ink blend(Ink from, Ink to, float amount) {
    const auto mix = [amount](float a, float b) { return a + (b - a) * amount; };
    return {mix(from.red, to.red), mix(from.green, to.green), mix(from.blue, to.blue), mix(from.alpha, to.alpha)};
}

Rml::ColourbPremultiplied Painter::color(Ink value) const {
    const float alpha = std::clamp(value.alpha * opacity_, 0.0f, 1.0f);
    const auto level = [alpha](float part) { return Rml::byte(std::clamp(part, 0.0f, 1.0f) * alpha * 255.0f + 0.5f); };
    return {level(value.red), level(value.green), level(value.blue), Rml::byte(alpha * 255.0f + 0.5f)};
}

Rml::Mesh& Painter::mesh(bool grimy) {
    if (batches_.empty() || batches_.back().is_grimy != grimy) batches_.push_back({{}, grimy});
    return batches_.back().mesh;
}

void Painter::add(std::span<const Point> points, Ink value, bool grimy) {
    if (points.size() < 3) return;
    Rml::Mesh& target = mesh(grimy);
    const int first = int(target.vertices.size());
    for (const Point& point : points) {
        target.vertices.push_back({point * unit_, color(value), point * (1.0f / kGrimeUnits)});
    }
    for (int i = 2; i < int(points.size()); ++i) {
        target.indices.insert(target.indices.end(), {first, first + i - 1, first + i});
    }
}

void Painter::polygon(std::span<const Point> points, Ink value) { add(points, value, false); }

void Painter::grime(std::initializer_list<Point> points, float strength) {
    add(std::span(points.begin(), points.size()), {1.0f, 1.0f, 1.0f, strength}, true);
}

void Painter::shaded(Point a, Point b, Point c, Point d, Ink first, Ink second) {
    Rml::Mesh& target = mesh(false);
    const int base = int(target.vertices.size());
    target.vertices.push_back({a * unit_, color(first), {}});
    target.vertices.push_back({b * unit_, color(first), {}});
    target.vertices.push_back({c * unit_, color(second), {}});
    target.vertices.push_back({d * unit_, color(second), {}});
    target.indices.insert(target.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

void Painter::rect(float left, float top, float width, float height, Ink value) {
    slab(left, top, width, height, 0.0f, value);
}

void Painter::slab(float left, float top, float width, float height, float slant, Ink value) {
    polygon({{left + slant, top}, {left + width + slant, top}, {left + width, top + height}, {left, top + height}},
            value);
}

void Painter::line(Point from, Point to, float width, Ink value) {
    const Point side = normal_of(from, to) * (width * 0.5f);
    polygon({from + side, to + side, to - side, from - side}, value);
}

void Painter::outline(std::initializer_list<Point> points, float width, Ink value) {
    path(std::span(points.begin(), points.size()), width, value, true);
}

void Painter::path(std::span<const Point> points, float width, Ink value, bool closed) {
    const int count = int(points.size());
    if (count < 2) return;
    Rml::Mesh& target = mesh(false);
    const int base = int(target.vertices.size());
    for (int i = 0; i < count; ++i) {
        const Point before = points[size_t(closed ? (i + count - 1) % count : std::max(i - 1, 0))];
        const Point after = points[size_t(closed ? (i + 1) % count : std::min(i + 1, count - 1))];
        const Point here = points[size_t(i)];
        const Point in = !closed && i == 0 ? normal_of(here, after) : normal_of(before, here);
        const Point out = !closed && i == count - 1 ? in : normal_of(here, after);
        const float bend = std::max(1.0f + in.x * out.x + in.y * out.y, 0.35f);
        const Point side = (in + out) * (width * 0.5f / bend);
        target.vertices.push_back({(here + side) * unit_, color(value), {}});
        target.vertices.push_back({(here - side) * unit_, color(value), {}});
    }
    for (int i = 0; i < (closed ? count : count - 1); ++i) {
        const int a = base + i * 2;
        const int b = base + (i + 1) % count * 2;
        target.indices.insert(target.indices.end(), {a, b, b + 1, a, b + 1, a + 1});
    }
}

void Painter::arc(const ArcBand& band, float from, float to, Ink value) {
    const int steps = std::max(1, int(std::ceil(std::abs(to - from) / 0.06f)));
    for (int i = 0; i < steps; ++i) {
        const float a = from + (to - from) * float(i) / float(steps);
        const float b = from + (to - from) * float(i + 1) / float(steps);
        polygon({around(band.center, band.outer, a), around(band.center, band.outer, b),
                 around(band.center, band.inner, b), around(band.center, band.inner, a)}, value);
    }
}

void Painter::hazard(float left, float top, float width, float height, float stripe, float slant, Ink value) {
    for (float x = left; x < left + width; x += stripe * 2.0f) {
        const float right = std::min(x + stripe, left + width);
        slab(x, top, right - x, height, slant, value);
    }
}

void Painter::barcode(float left, float top, float width, float height, uint32_t seed, Ink value) {
    Noise noise(seed);
    for (float x = left; x < left + width;) {
        const float bar = std::min(1.0f + std::floor(noise.next() * 3.0f), left + width - x);
        rect(x, top, bar, height, value);
        x += bar + 1.0f + std::floor(noise.next() * 3.0f);
    }
}

void Painter::bolt(Point center, float radius, Ink value) {
    std::array<Point, 6> corners;
    for (size_t i = 0; i < corners.size(); ++i) corners[i] = around(center, radius, float(i) * kPi / 3.0f + 0.3f);
    polygon(corners, value);
    line(around(center, radius * 0.6f, 0.8f), around(center, radius * 0.6f, 0.8f + kPi), radius * 0.35f,
         ink(0x04090A, value.alpha));
}

void Canvas::OnRender() {
    if (!paint_) return;
    Rml::RenderManager* manager = GetRenderManager();
    const float unit = GetComputedValues().font_size() / kDesignFontSize;
    const float opacity = GetComputedValues().opacity();
    const Point size = GetBox().GetSize(Rml::BoxArea::Content) / std::max(unit, 1e-3f);
    if (manager == nullptr) return;
    if (is_stale_ || size != drawn_size_ || unit != drawn_unit_ || opacity != drawn_opacity_) {
        Painter painter(unit, opacity);
        paint_(painter, size);
        layers_.clear();
        for (Painter::Batch& batch : painter.batches()) {
            layers_.push_back({manager->MakeGeometry(std::move(batch.mesh)), batch.is_grimy});
        }
        drawn_size_ = size;
        drawn_unit_ = unit;
        drawn_opacity_ = opacity;
        is_stale_ = false;
    }
    if (!grime_) {
        grime_ = manager->MakeCallbackTexture([](const Rml::CallbackTextureInterface& texture) {
            return texture.GenerateTexture(shared_grime(), {kGrimeSize, kGrimeSize});
        });
    }
    const Point offset = GetAbsoluteOffset(Rml::BoxArea::Content);
    for (const Layer& layer : layers_) layer.geometry.Render(offset, layer.is_grimy ? Rml::Texture(grime_) : Rml::Texture());
}

void register_canvas() {
    static Rml::ElementInstancerGeneric<Canvas> instancer;
    Rml::Factory::RegisterElementInstancer("hud-canvas", &instancer);
}

}

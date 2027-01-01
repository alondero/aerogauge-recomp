#pragma once

#include <RmlUi/Core.h>

#include <cstdint>
#include <functional>
#include <initializer_list>
#include <span>
#include <vector>

namespace aero::hud {

struct Ink {
    float red;
    float green;
    float blue;
    float alpha = 1.0f;

    constexpr Ink faded(float amount) const { return {red, green, blue, alpha * amount}; }
};

constexpr Ink ink(uint32_t rgb, float alpha = 1.0f) {
    return {float(rgb >> 16 & 0xFF) / 255.0f, float(rgb >> 8 & 0xFF) / 255.0f, float(rgb & 0xFF) / 255.0f, alpha};
}

Ink blend(Ink from, Ink to, float amount);

using Point = Rml::Vector2f;

struct ArcBand {
    Point center;
    float inner;
    float outer;
};

class Painter {
public:
    Painter(float unit, float opacity) : unit_(unit), opacity_(opacity) {}

    void polygon(std::initializer_list<Point> points, Ink color) { polygon(std::span(points.begin(), points.size()), color); }
    void polygon(std::span<const Point> points, Ink color);
    void grime(std::initializer_list<Point> points, float strength);
    void shaded(Point a, Point b, Point c, Point d, Ink first, Ink second);
    void rect(float left, float top, float width, float height, Ink color);
    void slab(float left, float top, float width, float height, float slant, Ink color);
    void line(Point from, Point to, float width, Ink color);
    void outline(std::initializer_list<Point> points, float width, Ink color);
    void path(std::span<const Point> points, float width, Ink color, bool closed);
    void arc(const ArcBand& band, float from, float to, Ink color);
    void hazard(float left, float top, float width, float height, float stripe, float slant, Ink color);
    void barcode(float left, float top, float width, float height, uint32_t seed, Ink color);
    void bolt(Point center, float radius, Ink color);

    struct Batch {
        Rml::Mesh mesh;
        bool is_grimy;
    };
    std::vector<Batch>& batches() { return batches_; }

private:
    Rml::Mesh& mesh(bool grimy);
    void add(std::span<const Point> points, Ink color, bool grimy);
    Rml::ColourbPremultiplied color(Ink value) const;

    float unit_;
    float opacity_;
    std::vector<Batch> batches_;
};

class Canvas : public Rml::Element {
public:
    using Paint = std::function<void(Painter&, Point size)>;

    explicit Canvas(const Rml::String& tag) : Rml::Element(tag) {}

    void set_paint(Paint paint) {
        paint_ = std::move(paint);
        is_stale_ = true;
    }
    void repaint() { is_stale_ = true; }

protected:
    void OnRender() override;

private:
    struct Layer {
        Rml::Geometry geometry;
        bool is_grimy;
    };

    Paint paint_;
    std::vector<Layer> layers_;
    Rml::CallbackTexture grime_;
    Point drawn_size_{};
    float drawn_unit_ = 0.0f;
    float drawn_opacity_ = -1.0f;
    bool is_stale_ = true;
};

void register_canvas();

}

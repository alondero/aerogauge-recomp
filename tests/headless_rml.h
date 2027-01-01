#pragma once

#include <RmlUi/Core.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace aero::test {

class CountingRender : public Rml::RenderInterface {
public:
    size_t triangles = 0;
    float right = 0.0f;
    float bottom = 0.0f;

private:
    std::vector<std::vector<Rml::Vertex>> meshes_;
    std::vector<size_t> sizes_;

    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                Rml::Span<const int> indices) override {
        meshes_.emplace_back(vertices.begin(), vertices.end());
        sizes_.push_back(indices.size() / 3);
        return meshes_.size();
    }
    void RenderGeometry(Rml::CompiledGeometryHandle mesh, Rml::Vector2f offset, Rml::TextureHandle) override {
        triangles += sizes_[mesh - 1];
        for (const Rml::Vertex& vertex : meshes_[mesh - 1]) {
            right = std::max(right, vertex.position.x + offset.x);
            bottom = std::max(bottom, vertex.position.y + offset.y);
        }
    }
    void ReleaseGeometry(Rml::CompiledGeometryHandle) override {}
    Rml::TextureHandle LoadTexture(Rml::Vector2i&, const Rml::String&) override { return 1; }
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>, Rml::Vector2i) override { return 1; }
    void ReleaseTexture(Rml::TextureHandle) override {}
    void EnableScissorRegion(bool) override {}
    void SetScissorRegion(Rml::Rectanglei) override {}
};

struct Box {
    std::string name;
    Rml::Vector2f start;
    Rml::Vector2f end;
};

inline int failures = 0;

inline void check(bool condition, const std::string& what) {
    if (condition) return;
    std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    ++failures;
}

inline bool overlaps(const Box& a, const Box& b) {
    return std::min(a.end.x, b.end.x) - std::max(a.start.x, b.start.x) > 1.0f &&
           std::min(a.end.y, b.end.y) - std::max(a.start.y, b.start.y) > 1.0f;
}

inline Box text_box(Rml::Element* element) {
    const float height = element->GetComputedValues().font_size() * 0.7f;
    const float wide = float(Rml::ElementUtilities::GetStringWidth(element, element->GetInnerRML()));
    const Rml::Vector2f offset = element->GetAbsoluteOffset(Rml::BoxArea::Content);
    const Rml::Vector2f size = element->GetBox().GetSize(Rml::BoxArea::Content);
    const auto align = element->GetComputedValues().text_align();
    const float spare = size.x - wide;
    const float left = align == Rml::Style::TextAlign::Center ? spare * 0.5f
                       : align == Rml::Style::TextAlign::Right ? spare : 0.0f;
    const Rml::Vector2f start = offset + Rml::Vector2f(left, (size.y - height) * 0.5f);
    return {element->GetClassNames(), start, start + Rml::Vector2f(wide, height)};
}

inline void check_boxes(const std::string& where, const std::vector<Box>& boxes, Rml::Vector2i size) {
    for (size_t i = 0; i < boxes.size(); ++i) {
        const Box& box = boxes[i];
        check(box.start.x >= 0 && box.start.y >= 0 && box.end.x <= float(size.x) && box.end.y <= float(size.y),
              where + ": " + box.name + " is clipped");
        for (size_t j = i + 1; j < boxes.size(); ++j) {
            check(!overlaps(box, boxes[j]), where + ": " + box.name + " overlaps " + boxes[j].name);
        }
    }
}

inline std::string text_of(Rml::ElementDocument* document, const char* selector) {
    Rml::Element* element = document->QuerySelector(selector);
    return element ? element->GetInnerRML() : "missing";
}

}

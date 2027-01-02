#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

int liveTextures = 0;

struct RenderTexture {
    int picture = 0;
    RenderTexture() { ++liveTextures; }
    ~RenderTexture() { --liveTextures; }
};
struct RenderTextureView {};
struct ShaderLibrary {};
struct RenderWorker {};

struct MultisampledSurface;

struct RenderTarget {
    std::shared_ptr<RenderTexture> texture;
    MultisampledSurface *surface = nullptr;
    bool sharesSurface = true;
    uint32_t width = 0, height = 0;
    int resolved = 0;
    bool resolvedTextureDirty = false;

    bool needsSurface() const { return sharesSurface && width != 0 && texture == nullptr; }
    void attachSurface(MultisampledSurface *newSurface);
    void detachSurface();
    void resolveTarget(RenderWorker *, const ShaderLibrary *) {
        if (resolvedTextureDirty) resolved = texture->picture;
        resolvedTextureDirty = false;
    }
    void restoreTarget(RenderWorker *, const ShaderLibrary *) { texture->picture = resolved; }
    void draw(int picture) { texture->picture = picture; resolvedTextureDirty = true; }
};

@SURFACE@

void RenderTarget::attachSurface(MultisampledSurface *newSurface) {
    surface = newSurface;
    texture = newSurface->texture;
}
void RenderTarget::detachSurface() {
    surface = nullptr;
    texture.reset();
}

struct RenderTargetManager {
    std::vector<std::unique_ptr<MultisampledSurface>> surfaces;
    std::unordered_map<uint64_t, std::unique_ptr<RenderTarget>> targetMap;

    std::unique_ptr<MultisampledSurface> createSurface(RenderWorker *, const RenderTarget &target) {
        auto surface = std::make_unique<MultisampledSurface>();
        surface->texture = std::make_shared<RenderTexture>();
        surface->width = target.width;
        surface->height = target.height;
        return surface;
    }
    bool attachSurface(RenderWorker *worker, RenderTarget &target);
    void takeSurface(RenderWorker *worker, RenderTarget &target, const ShaderLibrary *shaderLibrary);
    void resolveSurfaces(RenderWorker *worker, const ShaderLibrary *shaderLibrary, bool onlyIdle);
    std::vector<RenderTarget *> releaseIdleSurfaces();
};

@PRODUCTION@

RenderWorker worker;
ShaderLibrary library;
RenderTargetManager manager;

RenderTarget &target(uint64_t key, uint32_t height) {
    auto &entry = manager.targetMap[key];
    if (entry == nullptr) {
        entry = std::make_unique<RenderTarget>();
        entry->width = 3840;
        entry->height = height;
    }
    manager.attachSurface(&worker, *entry);
    return *entry;
}

void frame(uint64_t key, uint32_t height, int picture) {
    manager.releaseIdleSurfaces();
    RenderTarget &color = target(key, height);
    manager.takeSurface(&worker, color, &library);
    color.draw(picture);
    manager.resolveSurfaces(&worker, &library, true);
}

void expect(bool condition, const char *what) {
    if (!condition) {
        std::fprintf(stderr, "failed: %s\n", what);
        std::exit(1);
    }
}

int main(int, char **argv) {
    const std::string name = argv[1];
    if (name == "ring") {
        for (int i = 0; i < 40; i++) frame(i % 4, 2160, 100 + i);
        expect(liveTextures == 1, "four framebuffers share one surface");
    }
    else if (name == "contents") {
        for (int i = 0; i < 4; i++) frame(i, 2160, 100 + i);
        for (int i = 0; i < 4; i++) {
            RenderTarget &color = target(i, 2160);
            manager.takeSurface(&worker, color, &library);
            expect(color.texture->picture == 100 + i, "a framebuffer gets its own picture back");
        }
    }
    else if (name == "fresh") {
        frame(0, 2160, 7);
        RenderTarget &color = target(1, 2160);
        manager.takeSurface(&worker, color, &library);
        expect(color.texture->picture == 0, "a new framebuffer does not show another one's picture");
    }
    else if (name == "stale") {
        frame(9, 2169, 55);
        for (int i = 0; i < 20; i++) frame(i % 4, 2160, i);
        expect(liveTextures == 1, "a surface nobody draws to is released within 20 frames");
        RenderTarget &logo = target(9, 2169);
        manager.takeSurface(&worker, logo, &library);
        expect(logo.texture->picture == 55, "its picture survives the release");
    }
    else if (name == "present") {
        frame(0, 2160, 21);
        manager.resolveSurfaces(&worker, &library, false);
        RenderTarget &shown = *manager.targetMap[0];
        frame(1, 2160, 22);
        expect(!shown.resolvedTextureDirty && shown.resolved == 21, "the presented picture never needs the surface");
    }
    else {
        return 2;
    }
}

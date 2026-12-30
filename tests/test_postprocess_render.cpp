#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "render/rt64_raster_shader.h"
#include "render/rt64_scene_effects_renderer.h"
#include "contrib/plume/plume_vulkan.h"

namespace plume {
extern std::unique_ptr<RenderInterface> CreateVulkanInterface(RenderWindow window);
}

using namespace RT64;

namespace {

constexpr uint32_t kWidth = 640;
constexpr uint32_t kHeight = 480;
constexpr int kSkipped = 77;

void fill(RenderCommandList* list, uint32_t gray, RenderRect rect) {
    const float level = gray / 255.0f;
    list->clearColor(0, RenderColor(level, level, level, 1.0f), &rect, 1);
}

void draw_scene(RenderCommandList* list) {
    fill(list, 40, RenderRect(0, 0, kWidth, kHeight));
    for (int32_t x = 0; x < int32_t(kWidth); x += 16) fill(list, 90, RenderRect(x, 0, x + 8, kHeight));
    const RenderRect sign(300, 60, 340, 80);
    list->clearColor(0, RenderColor(1.0f, 0.5f, 0.0f, 1.0f), &sign, 1);
}

void copy_to_buffer(RenderCommandList* list, RenderTexture* texture, RenderBuffer* buffer) {
    VkBufferImageCopy copy = {};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {kWidth, kHeight, 1};
    vkCmdCopyImageToBuffer(static_cast<plume::VulkanCommandList*>(list)->vk, static_cast<plume::VulkanTexture*>(texture)->vk,
                           VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, static_cast<plume::VulkanBuffer*>(buffer)->vk, 1, &copy);
}

struct Case {
    const char* name;
    uint32_t samples;
    std::vector<RenderRect> views;
    SceneEffects effects;
};

SceneEffects strengths(float bloom, float blur, float vignette, float grade) {
    SceneEffects effects;
    effects.bloom = bloom;
    effects.speedBlur = blur;
    effects.vignette = vignette;
    effects.grade = grade;
    return effects;
}

void run(RenderInterface* interface, RenderDevice* device, const Case& test, const std::string& directory) {
    const RenderMultisampling multisampling = RasterShader::generateMultisamplingPattern(test.samples, false);
    ShaderLibrary shaders(false, false);
    shaders.setupCommonShaders(interface, device);
    shaders.setupMultisamplingShaders(interface, device, multisampling);
    RenderWorker worker(device, "Effects Test", RenderCommandListType::DIRECT);
    RenderTarget target(0, Framebuffer::Type::Color, multisampling, false);
    SceneEffectsRenderer renderer;
    const uint32_t row = kWidth * 4;
    auto readback = device->createBuffer(RenderBufferDesc::ReadbackBuffer(uint64_t(row) * kHeight));
    {
        RenderWorkerExecution execution(&worker);
        RenderCommandList* list = worker.commandList.get();
        target.resize(&worker, kWidth, kHeight);
        target.setupColorFramebuffer(&worker);
        list->barriers(RenderBarrierStage::GRAPHICS, RenderTextureBarrier(target.texture.get(), RenderTextureLayout::COLOR_WRITE));
        list->setFramebuffer(target.textureFramebuffer.get());
        draw_scene(list);
        for (const RenderRect& view : test.views) renderer.render(&worker, &shaders, &target, view, test.effects);

        target.markForResolve();
        target.resolveTarget(&worker, &shaders);
        RenderTexture* result = target.getResolvedTexture();
        list->barriers(RenderBarrierStage::COPY, RenderTextureBarrier(result, RenderTextureLayout::COPY_SOURCE));
        copy_to_buffer(list, result, readback.get());
    }
    const void* pixels = readback->map();
    std::ofstream(directory + "/" + test.name + ".rgba", std::ios::binary)
        .write(static_cast<const char*>(pixels), std::streamsize(row) * kHeight);
    readback->unmap();
}

}

int main(int argc, char** argv) {
    if (argc != 2) return EXIT_FAILURE;
    const auto interface = plume::CreateVulkanInterface(nullptr);
    const auto device = interface != nullptr ? interface->createDevice() : nullptr;
    if (device == nullptr) {
        std::puts("no Vulkan device");
        return kSkipped;
    }
    const RenderRect whole(0, 0, kWidth, kHeight);
    const RenderRect top(0, 0, kWidth, kHeight / 2);
    const Case cases[] = {
        {"plain", 1, {}, {}},
        {"plain_msaa", 4, {}, {}},
        {"bloom", 1, {whole}, strengths(0.6f, 0.0f, 0.0f, 0.0f)},
        {"blur", 1, {whole}, strengths(0.0f, 1.0f, 0.0f, 0.0f)},
        {"vignette", 1, {whole}, strengths(0.0f, 0.0f, 1.0f, 0.0f)},
        {"modern", 1, {whole}, strengths(0.4f, 0.6f, 0.3f, 1.0f)},
        {"modern_msaa", 4, {whole}, strengths(0.4f, 0.6f, 0.3f, 1.0f)},
        {"top_view", 1, {top}, strengths(0.85f, 0.8f, 0.45f, 1.0f)},
        {"thin_view", 1, {RenderRect(328, 0, 329, kHeight)}, strengths(0.0f, 1.0f, 1.0f, 0.0f)},
        {"both_views", 1, {top, RenderRect(0, kHeight / 2, kWidth, kHeight)}, strengths(0.85f, 0.8f, 0.45f, 1.0f)},
    };
    for (const Case& test : cases) run(interface.get(), device.get(), test, argv[1]);
    return EXIT_SUCCESS;
}

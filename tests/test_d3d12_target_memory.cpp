#include "plume_d3d12.h"

#include <cstdio>
#include <cstdlib>

using namespace plume;

namespace plume {
std::unique_ptr<RenderInterface> CreateD3D12Interface();
}

namespace {

constexpr int kSkip = 77;
constexpr uint32_t kWidth = 3840, kHeight = 2160, kRowWidth = 3840, kPixelBytes = 8;

void require(bool condition, const char* message) {
    if (condition) return;
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
}

bool one_piece(const RenderTexture* texture) {
    D3D12_HEAP_PROPERTIES properties{};
    D3D12_HEAP_FLAGS flags{};
    return SUCCEEDED(static_cast<const D3D12Texture*>(texture)->d3d->GetHeapProperties(&properties, &flags));
}

struct Gpu {
    std::unique_ptr<RenderInterface> api = CreateD3D12Interface();
    std::unique_ptr<RenderDevice> device = api ? api->createDevice() : nullptr;
    std::unique_ptr<RenderCommandQueue> queue;
    std::unique_ptr<RenderCommandList> list;
    std::unique_ptr<RenderCommandFence> fence;

    void run() {
        list->end();
        const RenderCommandList* lists[] = {list.get()};
        queue->executeCommandLists(lists, 1, nullptr, 0, nullptr, 0, fence.get());
        queue->waitForCommandFence(fence.get());
    }

    void move(RenderTexture* texture, RenderTextureLayout layout) {
        const RenderTextureBarrier barrier(texture, layout);
        list->barriers(RenderBarrierStage::ALL, nullptr, 0, &barrier, 1);
    }
};

void draws_and_resolves(Gpu& gpu, float red) {
    const RenderMultisampling samples(RenderSampleCount::COUNT_4);
    auto color = gpu.device->createTexture(
        RenderTextureDesc::ColorTarget(kWidth, kHeight, RenderFormat::R16G16B16A16_FLOAT, samples));
    auto depth = gpu.device->createTexture(
        RenderTextureDesc::DepthTarget(kWidth, kHeight, RenderFormat::D32_FLOAT, samples));
    auto resolved = gpu.device->createTexture(
        RenderTextureDesc::ColorTarget(kWidth, kHeight, RenderFormat::R16G16B16A16_FLOAT));
    for (const auto* texture : {color.get(), depth.get(), resolved.get()})
        require(!one_piece(texture), "a large target must not need one large piece of video memory");

    auto readback = gpu.device->createBuffer(
        RenderBufferDesc::ReadbackBuffer(uint64_t(kRowWidth) * kHeight * kPixelBytes));
    const RenderTexture* attachments[] = {color.get()};
    auto framebuffer = gpu.device->createFramebuffer(RenderFramebufferDesc(attachments, 1, depth.get()));
    gpu.list->begin();
    gpu.move(color.get(), RenderTextureLayout::COLOR_WRITE);
    gpu.move(depth.get(), RenderTextureLayout::DEPTH_WRITE);
    gpu.list->setFramebuffer(framebuffer.get());
    gpu.list->clearColor(0, RenderColor(red, 0.5f, 0.0f, 1.0f));
    gpu.list->clearDepthStencil(true, false, 1.0f);
    const RenderRect corner(kWidth - 64, kHeight - 64, kWidth, kHeight);
    gpu.list->clearColor(0, RenderColor(0.0f, 0.0f, 1.0f, 1.0f), &corner, 1);
    gpu.move(color.get(), RenderTextureLayout::RESOLVE_SOURCE);
    gpu.move(resolved.get(), RenderTextureLayout::RESOLVE_DEST);
    gpu.list->resolveTexture(resolved.get(), color.get());
    gpu.move(resolved.get(), RenderTextureLayout::COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION from{}, to{};
    from.pResource = static_cast<D3D12Texture*>(resolved.get())->d3d;
    from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    to.pResource = static_cast<D3D12Buffer*>(readback.get())->d3d;
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint = {DXGI_FORMAT_R16G16B16A16_FLOAT, kWidth, kHeight, 1, kRowWidth * kPixelBytes};
    static_cast<D3D12CommandList*>(gpu.list.get())->d3d->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    gpu.run();

    const auto* pixels = static_cast<const uint16_t*>(readback->map());
    const uint16_t expected_red = red == 1.0f ? 0x3C00 : 0x3400;
    for (uint32_t y = 0; y < kHeight; ++y) {
        for (uint32_t x = 0; x < kWidth; ++x) {
            const uint16_t* pixel = pixels + (size_t(y) * kRowWidth + x) * 4;
            const bool in_corner = x >= kWidth - 64 && y >= kHeight - 64;
            require(pixel[0] == (in_corner ? 0 : expected_red) && pixel[1] == (in_corner ? 0 : 0x3800) &&
                        pixel[2] == (in_corner ? 0x3C00 : 0),
                    "every pixel of a large target must keep what was drawn");
        }
    }
    readback->unmap();
}

}

int main() {
    Gpu gpu;
    if (!gpu.device) {
        std::puts("SKIP: no Direct3D 12 device");
        return kSkip;
    }
    D3D12_FEATURE_DATA_D3D12_OPTIONS options{};
    auto* d3d = static_cast<D3D12Device*>(gpu.device.get())->d3d;
    if (FAILED(d3d->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &options, sizeof(options))) ||
        options.TiledResourcesTier < D3D12_TILED_RESOURCES_TIER_2) {
        std::puts("SKIP: the device has no tiled resources");
        return kSkip;
    }
    gpu.queue = gpu.device->createCommandQueue(RenderCommandListType::DIRECT);
    gpu.list = gpu.queue->createCommandList();
    gpu.fence = gpu.device->createCommandFence();

    draws_and_resolves(gpu, 1.0f);
    draws_and_resolves(gpu, 0.25f);

    auto small = gpu.device->createTexture(RenderTextureDesc::ColorTarget(320, 240, RenderFormat::R8G8B8A8_UNORM));
    require(one_piece(small.get()), "small targets must keep the ordinary allocation");
    require(d3d->GetDeviceRemovedReason() == S_OK, "the device must survive");
    std::puts("PASS: large targets are built from small pieces and keep their pictures");
    return 0;
}

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>

using VkCommandBuffer = int;
struct VkOffset2D { int32_t x, y; };
struct VkExtent2D { uint32_t width, height; };
struct VkRect2D { VkOffset2D offset; VkExtent2D extent; };
struct RenderRect { int32_t left, top, right, bottom; };
struct VulkanCommandList {
    VkCommandBuffer vk = 1;
    void setScissors(const RenderRect *, uint32_t);
};

void vkCmdSetScissor(VkCommandBuffer, uint32_t, uint32_t count, const VkRect2D *rects) {
    std::printf("scissor");
    for (uint32_t i = 0; i < count; ++i) {
        const VkRect2D &r = rects[i];
        std::printf(" %d,%d,%u,%u", r.offset.x, r.offset.y, r.extent.width, r.extent.height);
    }
    std::printf("\n");
}

int main() {
    VulkanCommandList list;
    std::vector<RenderRect> rects;
    RenderRect r;
    while (std::scanf("%d,%d,%d,%d", &r.left, &r.top, &r.right, &r.bottom) == 4) rects.push_back(r);
    list.setScissors(rects.data(), uint32_t(rects.size()));
    return 0;
}

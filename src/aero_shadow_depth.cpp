#include "aero_shadow_depth.h"

#include "recomp.h"

namespace {

constexpr uint32_t kRdramAddressMask = 0x03FFFFFFu;
constexpr uint32_t kMaxDisplayListCommands = 200000u;

constexpr uint32_t kSetRenderModeCommand = 0xB900031Du;
constexpr uint32_t kCourseOpaqueRenderMode = 0xC8112078u;
constexpr uint32_t kCourseEdgeRenderMode = 0xC8110038u;
constexpr uint32_t kCarRenderMode = 0x00552078u;
constexpr uint32_t kShadowRenderMode = 0x00504240u;
constexpr uint32_t kSetGeometryModeCommand = 0xB7000000u;
constexpr uint32_t kSetOtherModeHighRenderModeCommand = 0xBA001402u;
constexpr uint32_t kShadowGeometryMode = 0x00002000u;
constexpr uint32_t kZBuffer = 0x00000001u;
constexpr uint32_t kZCompare = 0x00000010u;
constexpr uint32_t kZModeDecal = 0x00000C00u;
constexpr uint32_t kShadowDepthCompare = kZModeDecal | kZCompare;
constexpr uint32_t kEndDisplayListOpcode = 0xB8u;

uint32_t read_word(const uint8_t* rdram, uint32_t offset) {
    const gpr guest_address = 0xFFFFFFFF80000000ull + offset;
    return static_cast<uint32_t>(MEM_W(0, guest_address));
}

void write_word(uint8_t* rdram, uint32_t offset, uint32_t value) {
    const gpr guest_address = 0xFFFFFFFF80000000ull + offset;
    MEM_W(0, guest_address) = static_cast<int32_t>(value);
}

}

AeroShadowDepthResult aero_patch_racer_shadow_depth(uint8_t* rdram, uint32_t rdram_size,
                                                    const OSTask* task) {
    AeroShadowDepthResult result;
    if (rdram == nullptr || task == nullptr) return result;

    const uint32_t task_start = static_cast<uint32_t>(task->t.data_ptr) & kRdramAddressMask;
    if ((task_start & 7u) != 0 || task_start > rdram_size) return result;

    const uint32_t available_commands = (rdram_size - task_start) / 8u;
    const uint32_t command_count = available_commands < kMaxDisplayListCommands
        ? available_commands
        : kMaxDisplayListCommands;
    bool saw_depth_course = false;

    for (uint32_t cmd = 0; cmd < command_count; ++cmd) {
        const uint32_t offset = task_start + cmd * 8u;
        const uint32_t w0 = read_word(rdram, offset);
        const uint32_t w1 = read_word(rdram, offset + 4u);
        if ((w0 >> 24) == kEndDisplayListOpcode) return result;
        if (w0 != kSetRenderModeCommand) continue;

        if (w1 == kCourseOpaqueRenderMode || w1 == kCourseEdgeRenderMode) {
            ++result.course_modes;
            saw_depth_course = true;
            continue;
        }
        if (w1 == kCarRenderMode) {
            ++result.car_modes;
            saw_depth_course = false;
            continue;
        }
        if (w1 != kShadowRenderMode) continue;
        if (!saw_depth_course || cmd < 2u) {
            ++result.unpatched_passes;
            continue;
        }

        const uint32_t geometry_offset = offset - 16u;
        const uint32_t other_mode_offset = offset - 8u;
        if (read_word(rdram, geometry_offset) != kSetGeometryModeCommand ||
            read_word(rdram, geometry_offset + 4u) != kShadowGeometryMode ||
            read_word(rdram, other_mode_offset) != kSetOtherModeHighRenderModeCommand ||
            read_word(rdram, other_mode_offset + 4u) != 0u) {
            ++result.unpatched_passes;
            continue;
        }

        write_word(rdram, geometry_offset + 4u,
                   kShadowGeometryMode | kZBuffer);
        write_word(rdram, offset + 4u, w1 | kShadowDepthCompare);
        ++result.patched_passes;
    }
    return result;
}

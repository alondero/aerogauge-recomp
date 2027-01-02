#include "aero_display_list_bounds.h"

#include "aero_display_list.h"
#include "aero_guest.h"

namespace aero::full_track {
namespace {

constexpr int kMaximumDepth = 8;
constexpr uint32_t kMaximumCommands = 0x4000;
constexpr uint32_t kGuestMemorySize = 0x800000;
constexpr uint32_t kVertexSize = 0x10;
constexpr uint32_t kBranchList = 0x01;

enum Command : uint8_t {
    COMMAND_MATRIX = 0x01,
    COMMAND_LOAD_VERTICES = 0x04,
    COMMAND_CALL_LIST = 0x06,
    COMMAND_LOAD_CODE = 0xAF,
    COMMAND_BRANCH_ON_DEPTH = 0xB0,
    COMMAND_END_LIST = 0xB8,
};

gpr pointer(uint32_t address) { return static_cast<gpr>(static_cast<int32_t>(address)); }

bool readable(uint32_t address, uint32_t size) {
    return address % DISPLAY_COMMAND_SIZE == 0 && address - static_cast<uint32_t>(RDRAM_SEGMENT) <= kGuestMemorySize - size;
}

struct Walk {
    uint8_t* rdram;
    Box box;
    uint32_t commands = 0;

    bool vertices(uint32_t count, uint32_t address) {
        if (!readable(address, count * kVertexSize)) return false;
        for (uint32_t i = 0; i < count; ++i) {
            const gpr vertex = pointer(address + i * kVertexSize);
            box.add({static_cast<float>(ELEMENT_H(vertex, 0)), static_cast<float>(ELEMENT_H(vertex, 1)),
                     static_cast<float>(ELEMENT_H(vertex, 2))});
        }
        return true;
    }

    bool list(uint32_t address, int depth) {
        if (depth > kMaximumDepth) return false;
        for (;; address += DISPLAY_COMMAND_SIZE) {
            if (!readable(address, DISPLAY_COMMAND_SIZE) || ++commands > kMaximumCommands) return false;
            const uint32_t word = static_cast<uint32_t>(POINTEE_W(pointer(address)));
            const uint32_t argument = static_cast<uint32_t>(MEM_W(DISPLAY_COMMAND_ARGUMENT, pointer(address)));
            switch (word >> 24) {
                case COMMAND_LOAD_VERTICES:
                    if (!vertices(word >> 10 & 0x3F, argument)) return false;
                    break;
                case COMMAND_CALL_LIST:
                    if (!list(argument, depth + 1)) return false;
                    if ((word >> 16 & 0xFF) == kBranchList) return true;
                    break;
                case COMMAND_END_LIST:
                    return true;
                case COMMAND_MATRIX:
                case COMMAND_LOAD_CODE:
                case COMMAND_BRANCH_ON_DEPTH:
                    return false;
                default:
                    break;
            }
        }
    }
};

}

const Extent& ExtentCache::of(uint8_t* rdram, uint32_t display_list) {
    const auto [found, added] = extents_.try_emplace(display_list);
    if (added) {
        Walk walk{rdram, {}};
        const bool complete = walk.list(display_list, 0) && !walk.box.empty;
        found->second = {complete ? walk.box : Box{}, walk.commands, complete};
    }
    return found->second;
}

}

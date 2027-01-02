#pragma once

#include <cstdint>
#include <unordered_map>

#include "recomp.h"

#include "aero_full_track_culling.h"

namespace aero::full_track {

struct Extent {
    Box box;
    uint32_t commands = 0;
    bool known = false;
};

class ExtentCache {
public:
    const Extent& of(uint8_t* rdram, uint32_t display_list);
    void clear() { extents_.clear(); }

private:
    std::unordered_map<uint32_t, Extent> extents_;
};

}

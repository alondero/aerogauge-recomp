#pragma once

#include <cstdint>

namespace aero::full_track {

struct SectionOverride {
    uint8_t track;
    uint8_t zone;
    uint32_t display_list;
};

inline constexpr SectionOverride kPvsGatedExceptions[] = {
    {1, 13, 0x803903B8u},
    {1, 23, 0x80396070u},
    {2, 4, 0x803C8220u},
    {2, 4, 0x803C82B0u},
    {4, 9, 0x803CD540u},
    {4, 9, 0x803CD5D0u},
};

constexpr bool pvs_gated_section(uint8_t track, uint8_t zone,
                                 uint32_t display_list, uint16_t hw4) {
    if ((hw4 & 0x10u) != 0) return true;
    for (const SectionOverride& ex : kPvsGatedExceptions) {
        if (ex.track == track && ex.zone == zone &&
            ex.display_list == display_list) return true;
    }
    return false;
}

}

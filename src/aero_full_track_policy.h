#pragma once

#include <cstdint>

#include "aero_course_record_layout.h"
#include "aero_guest_assets.h"
#include "aero_render_layout.h"

namespace aero::full_track {

struct SectionOverride {
    uint8_t track;
    uint8_t zone;
    uint32_t display_lists[2];
};

inline constexpr SectionOverride kPvsGatedExceptions[] = {
    {COURSE_BIKINI_ISLAND, 13, SECTION_BIKINI_ISLAND_ROCK_WEDGE},
    {COURSE_BIKINI_ISLAND, 23, SECTION_BIKINI_ISLAND_PANELED_WALL},
    {COURSE_CHINATOWN, 4, SECTION_CHINATOWN_WALL_TOPS},
    {COURSE_CHINATOWN_JAM, 9, SECTION_CHINATOWN_JAM_WALL_TOPS},
};

constexpr bool pvs_gated_section(uint8_t track, uint8_t zone,
                                 uint32_t display_list, uint16_t flags) {
    if ((flags & ENTRY_DOUBLE_SIDED) != 0) return true;
    for (const SectionOverride& ex : kPvsGatedExceptions) {
        if (ex.track == track && ex.zone == zone &&
            (ex.display_lists[0] == display_list || ex.display_lists[1] == display_list)) return true;
    }
    return false;
}

}

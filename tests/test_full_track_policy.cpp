#undef NDEBUG
#include <cassert>

#include "src/aero_full_track_policy.h"

int main() {
    using aero::full_track::pvs_gated_section;

    assert(pvs_gated_section(0u, 4u, 0u, 0x10u));
    assert(pvs_gated_section(1u, 21u, 0u, 0x18u));

    assert(pvs_gated_section(1u, 13u, 0x803903B8u, 0x00u));
    assert(!pvs_gated_section(1u, 13u, 0x803903B0u, 0x00u));

    assert(!pvs_gated_section(1u, 12u, 0x803903B8u, 0x00u));
    assert(!pvs_gated_section(0u, 13u, 0x803903B8u, 0x00u));

    assert(pvs_gated_section(1u, 23u, 0x80396070u, 0x00u));
    assert(!pvs_gated_section(1u, 23u, 0x803961C8u, 0x00u));
    assert(!pvs_gated_section(1u, 22u, 0x80396070u, 0x00u));
    assert(!pvs_gated_section(0u, 23u, 0x80396070u, 0x00u));

    assert(pvs_gated_section(2u, 4u, 0x803C8220u, 0x00u));
    assert(!pvs_gated_section(2u, 4u, 0x803C8228u, 0x00u));
    assert(!pvs_gated_section(2u, 3u, 0x803C8220u, 0x00u));
    assert(!pvs_gated_section(3u, 4u, 0x803C8220u, 0x00u));
    assert(pvs_gated_section(2u, 4u, 0x803C82B0u, 0x00u));
    assert(!pvs_gated_section(2u, 4u, 0x803C82B8u, 0x00u));
    assert(!pvs_gated_section(2u, 3u, 0x803C82B0u, 0x00u));
    assert(!pvs_gated_section(3u, 4u, 0x803C82B0u, 0x00u));

    assert(pvs_gated_section(4u, 9u, 0x803CD540u, 0x00u));
    assert(!pvs_gated_section(4u, 9u, 0x803CD548u, 0x00u));
    assert(!pvs_gated_section(4u, 8u, 0x803CD540u, 0x00u));
    assert(!pvs_gated_section(5u, 9u, 0x803CD540u, 0x00u));
    assert(pvs_gated_section(4u, 9u, 0x803CD5D0u, 0x00u));
    assert(!pvs_gated_section(4u, 9u, 0x803CD5D8u, 0x00u));
    assert(!pvs_gated_section(4u, 8u, 0x803CD5D0u, 0x00u));
    assert(!pvs_gated_section(5u, 9u, 0x803CD5D0u, 0x00u));
}

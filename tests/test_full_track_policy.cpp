#undef NDEBUG
#include <cassert>

#include "src/aero_full_track_policy.h"

int main() {
    using aero::full_track::pvs_gated_section;

    assert(pvs_gated_section(0u, 4u, 0u, 0x10u));
    assert(pvs_gated_section(1u, 21u, 0u, 0x18u));
    assert(!pvs_gated_section(1u, 21u, 0u, 0xFFEFu));

    assert(pvs_gated_section(2u, 4u, 0x803C8220u, 0x00u));
    assert(!pvs_gated_section(3u, 4u, 0x803C8220u, 0x00u));
    assert(!pvs_gated_section(2u, 3u, 0x803C8220u, 0x00u));
    assert(!pvs_gated_section(2u, 4u, 0x803C8228u, 0x00u));
}

#undef NDEBUG
#include <cassert>
#include <algorithm>
#include <cstring>
#include <vector>
#include "aero_register_overlays.h"

#define PORT_SERVICES \
    EXPECTED_REPLACEMENT(0x800742F0, 0x8006C234, aero_pak_status) \
    EXPECTED_REPLACEMENT(0x80075290, 0x80075260, aero_pak_read) \
    EXPECTED_REPLACEMENT(0x80077260, 0x80077FE0, aero_pak_write) \
    EXPECTED_REPLACEMENT(0x8006BA60, 0x8006C820, guPerspectiveF)

#define EXPECTED_REPLACEMENT(usa, japan, name) extern "C" void name(uint8_t*, recomp_context*) {}
#include "native_replacements.inc"
PORT_SERVICES
#undef EXPECTED_REPLACEMENT

namespace usa {
#include "aero_mod_patch_guards.inc"
}
#ifdef AERO_JAPAN_SUPPORT
namespace japan {
#include "aero_mod_patch_guards_jp.inc"
}
#endif

static SectionTableEntry* registered_patches;
static size_t registered_patch_count;
static size_t crash_functions;
static SectionTableEntry registered_section;
static bool overlays_registered;

extern "C" void aero_crash_register_code_ptrs(uint32_t, uint32_t, FuncEntry*, size_t count) {
    crash_functions += count;
}
namespace recomp::overlays {
void register_overlays(const overlay_section_table_data_t& sections, const overlays_by_index_t&) {
    assert(sections.num_code_sections == 1);
    registered_section = sections.code_sections[0];
    overlays_registered = true;
}
void register_patches(const char*, size_t size, SectionTableEntry* sections, size_t count) {
    assert(overlays_registered && size == 0);
    registered_patches = sections;
    registered_patch_count = count;
}
}

struct ExpectedReplacement {
    uint32_t usa, japan;
    recomp_func_t* func;
};
static constexpr ExpectedReplacement expected_replacements[] = {
#define EXPECTED_REPLACEMENT(usa, japan, name) {usa, japan, name},
#include "native_replacements.inc"
PORT_SERVICES
#undef EXPECTED_REPLACEMENT
};

int main(int argc, char** argv) {
    std::span<const uint32_t> guards = usa::protected_mod_functions;
    std::span<const AeroNativeFunction> natives = usa::native_functions;
    bool japanese = false;
#ifdef AERO_JAPAN_SUPPORT
    if (argc > 1 && std::strcmp(argv[1], "jp") == 0) {
        japanese = true;
        guards = japan::protected_mod_functions;
        natives = japan::native_functions;
    }
#else
    (void)argc;
    (void)argv;
#endif
    constexpr uint32_t absent = 0;
    std::vector<AeroNativeFunction> present;
    for (const auto& expected : expected_replacements) {
        const uint32_t address = japanese ? expected.japan : expected.usa;
        if (address != absent) present.push_back({address, expected.func});
    }
    std::sort(present.begin(), present.end(),
        [](const auto& a, const auto& b) { return a.address < b.address; });
    const size_t count = present.size();
    assert(natives.size() == count);
    for (size_t i = 0; i < count; ++i) {
        assert(natives[i].address == present[i].address);
        assert(natives[i].func == present[i].func);
        assert(std::binary_search(guards.begin(), guards.end(), natives[i].address));
    }

    constexpr uint32_t base = 0x80000400;
    constexpr uint32_t translated = base + 0x40;
    std::vector<uint32_t> guarded(guards.begin(), guards.end());
    guarded.insert(std::lower_bound(guarded.begin(), guarded.end(), translated), translated);
    FuncEntry funcs[] = {
        {.func = nullptr, .offset = 4, .rom_size = 64},
        {.func = nullptr, .offset = translated - base, .rom_size = 64},
        {.func = nullptr, .offset = 0x123456, .rom_size = 64},
    };
    SectionTableEntry sections[] = {
        {.rom_addr = 0x1000, .ram_addr = base, .size = 0x200000,
         .funcs = funcs, .num_funcs = std::size(funcs)},
    };
    int overlays[] = {-1};
    aero_register_overlays({sections, 1, 1}, {overlays, 1}, guarded, natives);

    assert(crash_functions == std::size(funcs) + count);
    assert(registered_section.num_funcs == std::size(funcs) + count);
    const std::span registered(registered_section.funcs, registered_section.num_funcs);
    assert(std::is_sorted(registered.begin(), registered.end(),
        [](const FuncEntry& a, const FuncEntry& b) { return a.offset < b.offset; }));
    assert(registered.front().offset == 0 && registered.front().rom_size == 0);
    assert(registered[1].offset == 4 && registered[1].rom_size == 64);
    assert(registered.back().offset == 0x123456 && registered.back().rom_size == 64);
    for (const AeroNativeFunction& native : natives) {
        const auto found = std::find_if(registered.begin(), registered.end(),
            [&](const FuncEntry& entry) { return entry.offset == native.address - base; });
        assert(found != registered.end() && found->func == native.func && found->rom_size == 0);
    }

    assert(registered_patch_count == 1);
    assert(registered_patches[0].ram_addr == base);
    const std::span patched(registered_patches[0].funcs, registered_patches[0].num_funcs);
    assert(patched.size() == count + 1);
    assert(std::any_of(patched.begin(), patched.end(), [&](const FuncEntry& entry) {
        return entry.offset == translated - base && entry.rom_size == 0;
    }));
}

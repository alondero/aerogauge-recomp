#undef NDEBUG
#include <cassert>
#include <cstring>
#include "aero_register_overlays.h"

#define NATIVE_FUNCTION(name) extern "C" void name(uint8_t*, recomp_context*) {}
NATIVE_FUNCTION(aero_update_car_visibility)
NATIVE_FUNCTION(aero_intro_draw_ticker)
NATIVE_FUNCTION(aero_intro_draw_banner)
NATIVE_FUNCTION(aero_run_scene_frame)
NATIVE_FUNCTION(aero_intro_draw_overlays)
NATIVE_FUNCTION(aero_draw_race_outcome)
NATIVE_FUNCTION(aero_draw_lap_times)
NATIVE_FUNCTION(aero_draw_race_message)
NATIVE_FUNCTION(aero_draw_wrong_way)
NATIVE_FUNCTION(aero_draw_championship_results)
NATIVE_FUNCTION(aero_update_standings)
NATIVE_FUNCTION(aero_draw_hud_layers)
NATIVE_FUNCTION(aero_build_scene_viewport)
NATIVE_FUNCTION(aero_update_car)
NATIVE_FUNCTION(aero_rebuild_car_model)
NATIVE_FUNCTION(aero_update_car_animation)
NATIVE_FUNCTION(aero_player1_vehicle_input)
NATIVE_FUNCTION(aero_player2_vehicle_input)
NATIVE_FUNCTION(aero_schedule_rcp_tasks)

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
    {0x80007538, 0x80007980, aero_update_car_visibility},
    {0x8000D708, 0x8000DDA0, aero_intro_draw_ticker},
    {0x8000D97C, 0x8000E144, aero_intro_draw_banner},
    {0x80015C8C, 0x800165FC, aero_run_scene_frame},
    {0x800191FC, 0x80019C94, aero_intro_draw_overlays},
    {0x80019508, 0x80019FB4, aero_draw_race_outcome},
    {0x8001A020, 0x8001AA6C, aero_draw_lap_times},
    {0x8001AB94, 0x8001B628, aero_draw_race_message},
    {0x8001AC64, 0x8001B6FC, aero_draw_wrong_way},
    {0x8001C030, 0x8001C7C0, aero_draw_championship_results},
    {0x8001CF48, 0x8001D720, aero_update_standings},
    {0x80022408, 0x80022E38, aero_draw_hud_layers},
    {0x800227E4, 0x80023238, aero_build_scene_viewport},
    {0x80058114, 0x80058308, aero_update_car},
    {0x8005A034, 0x8005A38C, aero_rebuild_car_model},
    {0x8005A2D4, 0x8005A660, aero_update_car_animation},
    {0x8005C750, 0x8005CCD0, aero_player1_vehicle_input},
    {0x8005C878, 0x8005CDF4, aero_player2_vehicle_input},
    {0x80065240, 0x80065BE8, aero_schedule_rcp_tasks},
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
    constexpr size_t count = std::size(expected_replacements);
    assert(natives.size() == count);
    for (size_t i = 0; i < count; ++i) {
        const auto& expected = expected_replacements[i];
        assert(natives[i].address == (japanese ? expected.japan : expected.usa));
        assert(natives[i].func == expected.func);
        assert(std::binary_search(guards.begin(), guards.end(), natives[i].address));
    }

    constexpr uint32_t base = 0x80000400;
    const uint32_t glyph_builder = japanese ? 0x8002025C : 0x8001F998;
    FuncEntry funcs[] = {
        {.func = nullptr, .offset = 0, .rom_size = 64},
        {.func = nullptr, .offset = glyph_builder - base, .rom_size = 64},
        {.func = nullptr, .offset = 0x123456, .rom_size = 64},
    };
    SectionTableEntry sections[] = {
        {.rom_addr = 0x1000, .ram_addr = base, .size = 0x200000,
         .funcs = funcs, .num_funcs = std::size(funcs)},
    };
    int overlays[] = {-1};
    aero_register_overlays({sections, 1, 1}, {overlays, 1}, guards, natives);

    assert(crash_functions == std::size(funcs) + count);
    assert(registered_section.num_funcs == std::size(funcs) + count);
    const std::span registered(registered_section.funcs, registered_section.num_funcs);
    assert(std::is_sorted(registered.begin(), registered.end(),
        [](const FuncEntry& a, const FuncEntry& b) { return a.offset < b.offset; }));
    assert(registered.front().offset == 0 && registered.front().rom_size == 64);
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
        return entry.offset == glyph_builder - base && entry.rom_size == 0;
    }));
}

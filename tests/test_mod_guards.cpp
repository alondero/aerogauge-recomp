#undef NDEBUG
#include <cassert>
#include <cstring>
#include "aero_register_overlays.h"

#define NATIVE_FUNCTION(name) extern "C" void name(uint8_t*, recomp_context*) {}
NATIVE_FUNCTION(aero_attach_camera)
NATIVE_FUNCTION(aero_update_camera_course)
NATIVE_FUNCTION(aero_register_course_sections)
NATIVE_FUNCTION(aero_register_course_objects)
NATIVE_FUNCTION(aero_update_car_visibility)
NATIVE_FUNCTION(aero_register_section_node)
NATIVE_FUNCTION(aero_reset_section_list)
NATIVE_FUNCTION(aero_register_object_node)
NATIVE_FUNCTION(aero_intro_draw_ticker)
NATIVE_FUNCTION(aero_intro_draw_banner)
NATIVE_FUNCTION(aero_publish_car_gauges)
NATIVE_FUNCTION(aero_run_scene_frame)
NATIVE_FUNCTION(aero_load_scene_overlay)
NATIVE_FUNCTION(aero_load_common_assets)
NATIVE_FUNCTION(aero_run_race_scene)
NATIVE_FUNCTION(aero_split_race_time)
NATIVE_FUNCTION(aero_enter_race_phase)
NATIVE_FUNCTION(aero_toggle_pause)
NATIVE_FUNCTION(aero_setup_race)
NATIVE_FUNCTION(aero_draw_layer_overlays)
NATIVE_FUNCTION(aero_intro_draw_overlays)
NATIVE_FUNCTION(aero_draw_race_outcome)
NATIVE_FUNCTION(aero_draw_lap_times)
NATIVE_FUNCTION(aero_draw_race_message)
NATIVE_FUNCTION(aero_draw_wrong_way)
NATIVE_FUNCTION(aero_draw_championship_results)
NATIVE_FUNCTION(aero_update_standings)
NATIVE_FUNCTION(aero_init_render_frames)
NATIVE_FUNCTION(aero_render_game_frame)
NATIVE_FUNCTION(aero_build_frame_display_list)
NATIVE_FUNCTION(aero_submit_graphics_task)
NATIVE_FUNCTION(aero_clear_frame_buffers)
NATIVE_FUNCTION(aero_set_segment)
NATIVE_FUNCTION(aero_begin_display_list)
NATIVE_FUNCTION(aero_end_display_list)
NATIVE_FUNCTION(aero_emit_clip_ratio)
NATIVE_FUNCTION(aero_init_node)
NATIVE_FUNCTION(aero_reset_node)
NATIVE_FUNCTION(aero_colors_equal)
NATIVE_FUNCTION(aero_select_material)
NATIVE_FUNCTION(aero_emit_geometry_mode)
NATIVE_FUNCTION(aero_prepare_render_frame)
NATIVE_FUNCTION(aero_draw_hud_layers)
NATIVE_FUNCTION(aero_build_node_matrices)
NATIVE_FUNCTION(aero_build_layer_viewport)
NATIVE_FUNCTION(aero_build_scene_viewport)
NATIVE_FUNCTION(aero_orient_billboards)
NATIVE_FUNCTION(aero_draw_node_tree)
NATIVE_FUNCTION(aero_emit_billboard_matrix)
NATIVE_FUNCTION(aero_update_car)
NATIVE_FUNCTION(aero_rebuild_car_model)
NATIVE_FUNCTION(aero_update_car_animation)
NATIVE_FUNCTION(aero_player1_vehicle_input)
NATIVE_FUNCTION(aero_player2_vehicle_input)
NATIVE_FUNCTION(aero_map_vehicle_controls)
NATIVE_FUNCTION(aero_step_steering)
NATIVE_FUNCTION(aero_step_pitch)
NATIVE_FUNCTION(aero_control_countdown)
NATIVE_FUNCTION(aero_control_race)
NATIVE_FUNCTION(aero_control_respawn)
NATIVE_FUNCTION(aero_control_idle)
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
    {0x800062A0, 0x80006580, aero_attach_camera},
    {0x8000631C, 0x80006604, aero_update_camera_course},
    {0x80007150, 0x8000757C, aero_register_course_sections},
    {0x80007310, 0x80007758, aero_register_course_objects},
    {0x80007538, 0x80007980, aero_update_car_visibility},
    {0x800077B4, 0x80007C38, aero_register_section_node},
    {0x800078A8, 0x80007D38, aero_reset_section_list},
    {0x8000791C, 0x80007DA8, aero_register_object_node},
    {0x8000D708, 0x8000DDA0, aero_intro_draw_ticker},
    {0x8000D97C, 0x8000E144, aero_intro_draw_banner},
    {0x80010628, 0x80010B8C, aero_publish_car_gauges},
    {0x80015C8C, 0x800165FC, aero_run_scene_frame},
    {0x80015D70, 0x800166E4, aero_load_scene_overlay},
    {0x80015F2C, 0x800168A0, aero_load_common_assets},
    {0x80015FD0, 0x80016940, aero_run_race_scene},
    {0x80016238, 0x80016BCC, aero_split_race_time},
    {0x800162C0, 0x80016C58, aero_enter_race_phase},
    {0x80016B58, 0x80017500, aero_toggle_pause},
    {0x80016B7C, 0x80017524, aero_setup_race},
    {0x80018EA0, 0x80019930, aero_draw_layer_overlays},
    {0x800191FC, 0x80019C94, aero_intro_draw_overlays},
    {0x80019508, 0x80019FB4, aero_draw_race_outcome},
    {0x8001A020, 0x8001AA6C, aero_draw_lap_times},
    {0x8001AB94, 0x8001B628, aero_draw_race_message},
    {0x8001AC64, 0x8001B6FC, aero_draw_wrong_way},
    {0x8001C030, 0x8001C7C0, aero_draw_championship_results},
    {0x8001CF48, 0x8001D720, aero_update_standings},
    {0x8001E4E0, 0x8001ED60, aero_init_render_frames},
    {0x8001E540, 0x8001EDC0, aero_render_game_frame},
    {0x8001E8D8, 0x8001F178, aero_build_frame_display_list},
    {0x8001EB1C, 0x8001F3C8, aero_submit_graphics_task},
    {0x8001EC78, 0x8001F524, aero_clear_frame_buffers},
    {0x8001F150, 0x8001F9F0, aero_set_segment},
    {0x8001F174, 0x8001FA14, aero_begin_display_list},
    {0x8001F2BC, 0x8001FB5C, aero_end_display_list},
    {0x8001F2E8, 0x8001FB88, aero_emit_clip_ratio},
    {0x800204E0, 0x80020E30, aero_init_node},
    {0x80020504, 0x80020E54, aero_reset_node},
    {0x80020EA8, 0x80021888, aero_colors_equal},
    {0x80021674, 0x80022064, aero_select_material},
    {0x800216E0, 0x800220D8, aero_emit_geometry_mode},
    {0x800222C0, 0x80022CE0, aero_prepare_render_frame},
    {0x80022408, 0x80022E38, aero_draw_hud_layers},
    {0x800226AC, 0x800230F4, aero_build_node_matrices},
    {0x80022788, 0x800231DC, aero_build_layer_viewport},
    {0x800227E4, 0x80023238, aero_build_scene_viewport},
    {0x80022B40, 0x800235FC, aero_orient_billboards},
    {0x80022C30, 0x80023700, aero_draw_node_tree},
    {0x80022FD0, 0x80023ADC, aero_emit_billboard_matrix},
    {0x80058114, 0x80058308, aero_update_car},
    {0x8005A034, 0x8005A38C, aero_rebuild_car_model},
    {0x8005A2D4, 0x8005A660, aero_update_car_animation},
    {0x8005C750, 0x8005CCD0, aero_player1_vehicle_input},
    {0x8005C878, 0x8005CDF4, aero_player2_vehicle_input},
    {0x8005C9E4, 0x8005CF60, aero_map_vehicle_controls},
    {0x8005CB50, 0x8005D0E4, aero_step_steering},
    {0x8005CC48, 0x8005D228, aero_step_pitch},
    {0x8005CD40, 0x8005D36C, aero_control_countdown},
    {0x8005CED4, 0x8005D520, aero_control_race},
    {0x8005D04C, 0x8005D6A8, aero_control_respawn},
    {0x8005D14C, 0x8005D7BC, aero_control_idle},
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

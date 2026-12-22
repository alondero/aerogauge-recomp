#ifndef AERO_REGISTER_OVERLAYS_H
#define AERO_REGISTER_OVERLAYS_H

#include "librecomp/overlays.hpp"
#include <algorithm>
#include <span>
#include <vector>

extern "C" void aero_crash_register_code_ptrs(
    uint32_t ram_addr, uint32_t size, FuncEntry* funcs, size_t num_funcs);

struct AeroNativeFunction {
    uint32_t address;
    recomp_func_t* func;
};

inline void aero_register_overlays(
    const recomp::overlays::overlay_section_table_data_t& sections,
    const recomp::overlays::overlays_by_index_t& overlays,
    std::span<const uint32_t> protected_mod_functions,
    std::span<const AeroNativeFunction> native_functions) {
    static std::vector<std::vector<FuncEntry>> section_functions(sections.num_code_sections);
    static std::vector<std::vector<FuncEntry>> patched_functions(sections.num_code_sections);
    static std::vector<SectionTableEntry> patched_sections;
    for (size_t i = 0; i < sections.num_code_sections; i++) {
        SectionTableEntry& sec = sections.code_sections[i];
        auto& functions = section_functions[i];
        functions.assign(sec.funcs, sec.funcs + sec.num_funcs);
        for (const AeroNativeFunction& native : native_functions) {
            if (native.address >= sec.ram_addr && native.address - sec.ram_addr < sec.size) {
                functions.push_back({.func = native.func,
                                     .offset = native.address - sec.ram_addr, .rom_size = 0});
            }
        }
        std::sort(functions.begin(), functions.end(),
                  [](const FuncEntry& a, const FuncEntry& b) { return a.offset < b.offset; });
        sec.funcs = functions.data();
        sec.num_funcs = functions.size();
        aero_crash_register_code_ptrs(sec.ram_addr, sec.size, sec.funcs, sec.num_funcs);
        for (FuncEntry& function : functions) {
            if (std::binary_search(protected_mod_functions.begin(),
                                   protected_mod_functions.end(),
                                   sec.ram_addr + function.offset)) {
                function.rom_size = 0;
                patched_functions[i].push_back(function);
            }
        }
        if (!patched_functions[i].empty()) {
            auto patched = sec;
            patched.funcs = patched_functions[i].data();
            patched.num_funcs = patched_functions[i].size();
            patched_sections.push_back(patched);
        }
    }

    recomp::overlays::register_overlays(sections, overlays);
    static constexpr char empty_patch_data = 0;
    recomp::overlays::register_patches(&empty_patch_data, 0,
        patched_sections.data(), patched_sections.size());
}

#endif

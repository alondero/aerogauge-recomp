
#ifndef AERO_CRASH_H
#define AERO_CRASH_H

#include <cstdint>
#include <cstdio>

namespace aero::crash {

struct SymbolInfo {
    const char* name;
    uint32_t    vram;
    uint32_t    size;
};

void install();

void record_recent(uint32_t vram, uint32_t ra_vram);

const SymbolInfo* lookup(uint32_t vram, uint32_t* out_offset_bytes = nullptr);

[[noreturn]] void crash_dump_and_die(const char* reason);

}

#endif

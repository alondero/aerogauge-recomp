#include <stddef.h>

#include "pak_operations.h"

#define OPERATIONS(X) \
    X(open, func_8006B440, aero_open_pak) \
    X(create, func_8006F040, aero_create_pak_note) \
    X(find, func_8006CDE0, aero_find_pak_note) \
    X(transfer, func_8006EC1C, aero_transfer_pak_note) \
    X(remove, func_8006D820, aero_delete_pak_note) \
    X(count, func_8006CFA0, aero_count_pak_notes) \
    X(free_bytes, func_8006D0F0, aero_count_free_pak_bytes) \
    X(describe, func_8006D2D0, aero_describe_pak_note) \
    X(refresh, func_8006D5C0, aero_refresh_pak_id)

#define DEPENDENCIES(X) \
    X(0x80065E30u, osCreateMesgQueue_recomp) \
    X(0x80066090u, osRecvMesg_recomp) \
    X(0x800686D0u, osSendMesg_recomp) \
    X(0x80076D10u, osGetCount_recomp) \
    X(0x800742F0u, aero_pak_status) \
    X(0x80075290u, aero_pak_read) \
    X(0x80077260u, aero_pak_write) \
    X(0x800740F0u, func_800740F0) \
    X(0x80074134u, func_80074134)

#define DECLARE_OPERATION(field, rom, native) recomp_func_t rom, native;
#define DECLARE_DEPENDENCY(address, function) recomp_func_t function;
OPERATIONS(DECLARE_OPERATION)
DEPENDENCIES(DECLARE_DEPENDENCY)

#define ROM_FIELD(field, rom, native) .field = rom,
#define NATIVE_FIELD(field, rom, native) .field = native,
const PakOperations rom_pak_operations = {OPERATIONS(ROM_FIELD)};
const PakOperations native_pak_operations = {OPERATIONS(NATIVE_FIELD)};

recomp_func_t* pak_dependency(uint32_t address) {
#define FIND_DEPENDENCY(entry, function) if (address == entry) return function;
    DEPENDENCIES(FIND_DEPENDENCY)
    return NULL;
}

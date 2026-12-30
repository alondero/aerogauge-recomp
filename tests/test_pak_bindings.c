#include <stddef.h>

#include "aero_guest_sdk.h"
#include "pak_operations.h"

#ifdef TEST_JP_ROM
recomp_func_t jp_func_8006C194, aero_mount_pak;
#define ROM_MOUNT    jp_func_8006C194
#define NATIVE_MOUNT aero_mount_pak
int aero_japan = 1;
#define ROM_FUNCTION(us, jp) jp_func_##jp
#define ROM_ADDRESS(us, jp)  0x##jp##u
#else
#define ROM_MOUNT    NULL
#define NATIVE_MOUNT NULL
#define ROM_FUNCTION(us, jp) func_##us
#define ROM_ADDRESS(us, jp)  0x##us##u
#endif

#define OPERATIONS(X) \
    X(open, ROM_FUNCTION(8006B440, 8006C310), aero_open_pak) \
    X(create, ROM_FUNCTION(8006F040, 8006F650), aero_create_pak_note) \
    X(find, ROM_FUNCTION(8006CDE0, 8006F060), aero_find_pak_note) \
    X(transfer, ROM_FUNCTION(8006EC1C, 8006F2E0), aero_transfer_pak_note) \
    X(remove, ROM_FUNCTION(8006D820, 8006E500), aero_delete_pak_note) \
    X(count, ROM_FUNCTION(8006CFA0, 8006DF70), aero_count_pak_notes) \
    X(free_bytes, ROM_FUNCTION(8006D0F0, 8006E0A0), aero_count_free_pak_bytes) \
    X(describe, ROM_FUNCTION(8006D2D0, 8006E250), aero_describe_pak_note) \
    X(refresh, ROM_FUNCTION(8006D5C0, 8006BF90), aero_refresh_pak_id)

#define DEPENDENCIES(X) \
    X(AERO_ENTRY(osCreateMesgQueue), osCreateMesgQueue_recomp) \
    X(AERO_ENTRY(osRecvMesg), osRecvMesg_recomp) \
    X(AERO_ENTRY(osSendMesg), osSendMesg_recomp) \
    X(AERO_ENTRY(osGetCount), osGetCount_recomp) \
    X(ROM_ADDRESS(800742F0, 8006C234), aero_pak_status) \
    X(ROM_ADDRESS(80075290, 80075260), aero_pak_read) \
    X(ROM_ADDRESS(80077260, 80077FE0), aero_pak_write) \
    X(ROM_ADDRESS(800740F0, 80074410), ROM_FUNCTION(800740F0, 80074410)) \
    X(ROM_ADDRESS(80074134, 80074454), ROM_FUNCTION(80074134, 80074454))

#define DECLARE_OPERATION(field, rom, native) recomp_func_t rom, native;
#define DECLARE_DEPENDENCY(address, function) recomp_func_t function;
OPERATIONS(DECLARE_OPERATION)
DEPENDENCIES(DECLARE_DEPENDENCY)

#define ROM_FIELD(field, rom, native) .field = rom,
#define NATIVE_FIELD(field, rom, native) .field = native,
const PakOperations rom_pak_operations = {OPERATIONS(ROM_FIELD) .mount = ROM_MOUNT};
const PakOperations native_pak_operations = {OPERATIONS(NATIVE_FIELD) .mount = NATIVE_MOUNT};

recomp_func_t* pak_dependency(uint32_t address) {
#define FIND_DEPENDENCY(entry, function) if (address == entry) return function;
    DEPENDENCIES(FIND_DEPENDENCY)
    return NULL;
}
